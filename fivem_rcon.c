#include "php.h"
#include "ext/standard/info.h"
#include "php_network.h"
#include "php_streams.h"
#include "php_fivem_rcon.h"

int le_fx_rcon;

/* 资源销毁函数，当用户调用 disconnect 或脚本结束时自动执行 */
static void fx_rcon_dtor(zend_resource *rsrc) {
    fx_rcon_t *rcon = (fx_rcon_t *)rsrc->ptr;
    if (rcon) {
        if (rcon->stream) {
            php_stream_close(rcon->stream);
        }
        if (rcon->password) {
            efree(rcon->password);
        }
        efree(rcon);
    }
}

/* 声明参数类型 (PHP 8+ 标准) */
ZEND_BEGIN_ARG_INFO_EX(arginfo_fx_rcon_connect, 0, 0, 3)
    ZEND_ARG_TYPE_INFO(0, host, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, port, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, password, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, timeout, IS_LONG, 0, "10")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_fx_rcon_disconnect, 0, 0, 1)
    ZEND_ARG_INFO(0, conn)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_fx_rcon_execute, 0, 0, 2)
    ZEND_ARG_INFO(0, conn)
    ZEND_ARG_TYPE_INFO(0, command, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_fx_rcon_ping, 0, 0, 1)
    ZEND_ARG_INFO(0, conn)
ZEND_END_ARG_INFO()

/* PHP 函数实现: fx_rcon_connect */
PHP_FUNCTION(fx_rcon_connect) {
    char *host, *password;
    size_t host_len, password_len;
    zend_long port;
    zend_long timeout = 10;

    ZEND_PARSE_PARAMETERS_START(3, 4)
        Z_PARAM_STRING(host, host_len)
        Z_PARAM_LONG(port)
        Z_PARAM_STRING(password, password_len)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(timeout)
    ZEND_PARSE_PARAMETERS_END();

    char *transport_string;
    spprintf(&transport_string, 0, "udp://%s:" ZEND_LONG_FMT, host, port);

    struct timeval tv;
    tv.tv_sec = timeout;
    tv.tv_usec = 0;

    int errcode = 0;
    zend_string *errstr = NULL;
    
    php_stream *stream = php_stream_xport_create(transport_string, strlen(transport_string),
                            REPORT_ERRORS,
                            STREAM_XPORT_CLIENT | STREAM_XPORT_CONNECT,
                            NULL, &tv, NULL, &errstr, &errcode);
    efree(transport_string);

    if (!stream) {
        if (errstr) {
            php_error_docref(NULL, E_WARNING, "FiveM Rcon Connection failed: %s", ZSTR_VAL(errstr));
            zend_string_release(errstr);
        }
        RETURN_FALSE;
    }

    php_stream_set_option(stream, PHP_STREAM_OPTION_READ_TIMEOUT, 0, &tv);
    php_stream_set_option(stream, PHP_STREAM_OPTION_BLOCKING, 1, NULL);

    fx_rcon_t *rcon = emalloc(sizeof(fx_rcon_t));
    rcon->stream = stream;
    rcon->password = estrndup(password, password_len);

    RETURN_RES(zend_register_resource(rcon, le_fx_rcon));
}

/* PHP 函数实现: fx_rcon_disconnect */
PHP_FUNCTION(fx_rcon_disconnect) {
    zval *zconn;

    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_RESOURCE(zconn)
    ZEND_PARSE_PARAMETERS_END();

    // 销毁资源会自动调用 fx_rcon_dtor
    zend_list_close(Z_RES_P(zconn));
    RETURN_TRUE;
}

/* PHP 函数实现: fx_rcon_execute */
PHP_FUNCTION(fx_rcon_execute) {
    zval *zconn;
    char *command;
    size_t command_len;

    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_RESOURCE(zconn)
        Z_PARAM_STRING(command, command_len)
    ZEND_PARSE_PARAMETERS_END();

    fx_rcon_t *rcon = (fx_rcon_t *)zend_fetch_resource(Z_RES_P(zconn), "FiveM Rcon Connection", le_fx_rcon);
    if (!rcon) {
        RETURN_FALSE;
    }

    char *payload;
    int payload_len = spprintf(&payload, 0, "\xFF\xFF\xFF\xFFrcon %s %s", rcon->password, command);

    // 写入命令 (加 1 以包含 \x00 结束符，兼容参考类的写法)
    ssize_t written = php_stream_write(rcon->stream, payload, payload_len + 1);
    efree(payload);

    if (written <= 0) {
        RETURN_FALSE;
    }

    char buf[65536];
    zend_string *result = zend_string_init("", 0, 0);

    // 优化 UDP 阻塞：第一次读取使用默认超时，如果有后续数据则将超时缩短为 100ms 防止死锁
    struct timeval short_tv = {0, 100000}; 
    int first_read = 1;

    while (!php_stream_eof(rcon->stream)) {
        ssize_t read_bytes = php_stream_read(rcon->stream, buf, sizeof(buf));
        if (read_bytes <= 0) {
            break;
        }

        if (first_read) {
            php_stream_set_option(rcon->stream, PHP_STREAM_OPTION_READ_TIMEOUT, 0, &short_tv);
            first_read = 0;
        }

        char *start = buf;
        ssize_t actual_len = read_bytes;

        // 剥离头部 "\xFF\xFF\xFF\xFFprint\n" (占用 10 字节)
        if (read_bytes >= 10 && memcmp(buf, "\xFF\xFF\xFF\xFFprint\n", 10) == 0) {
            start += 10;
            actual_len -= 10;
        } else if (read_bytes >= 9 && memcmp(buf, "\xFF\xFF\xFF\xFFprint", 9) == 0) {
            // 容错：有些服务器不带 \n
            start += 9;
            actual_len -= 9;
        }

        if (actual_len > 0) {
            size_t old_len = ZSTR_LEN(result);
            result = zend_string_realloc(result, old_len + actual_len, 0);
            memcpy(ZSTR_VAL(result) + old_len, start, actual_len);
            ZSTR_VAL(result)[ZSTR_LEN(result)] = '\0';
        }
    }

    // 恢复默认超时，以防后续复用
    struct timeval tv = {10, 0};
    php_stream_set_option(rcon->stream, PHP_STREAM_OPTION_READ_TIMEOUT, 0, &tv);

    RETURN_STR(result);
}

/* PHP 函数实现: fx_rcon_ping */
PHP_FUNCTION(fx_rcon_ping) {
    zval *zconn;

    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_RESOURCE(zconn)
    ZEND_PARSE_PARAMETERS_END();

    fx_rcon_t *rcon = (fx_rcon_t *)zend_fetch_resource(Z_RES_P(zconn), "FiveM Rcon Connection", le_fx_rcon);
    if (!rcon) {
        RETURN_FALSE;
    }

    // Ping 的原理是发一条空的或者 info 指令看是否有响应
    char *payload;
    int payload_len = spprintf(&payload, 0, "\xFF\xFF\xFF\xFFrcon %s sv_lan", rcon->password);
    ssize_t written = php_stream_write(rcon->stream, payload, payload_len + 1);
    efree(payload);

    if (written <= 0) {
        RETURN_FALSE;
    }

    // 尝试读取返回
    char buf[1024];
    struct timeval short_tv = {0, 500000}; // 0.5秒超时
    php_stream_set_option(rcon->stream, PHP_STREAM_OPTION_READ_TIMEOUT, 0, &short_tv);
    
    ssize_t read_bytes = php_stream_read(rcon->stream, buf, sizeof(buf));

    // 恢复超时
    struct timeval tv = {10, 0};
    php_stream_set_option(rcon->stream, PHP_STREAM_OPTION_READ_TIMEOUT, 0, &tv);

    if (read_bytes > 0) {
        RETURN_TRUE;
    }
    RETURN_FALSE;
}

/* 注册扩展函数 */
const zend_function_entry fivem_rcon_functions[] = {
    PHP_FE(fx_rcon_connect, arginfo_fx_rcon_connect)
    PHP_FE(fx_rcon_disconnect, arginfo_fx_rcon_disconnect)
    PHP_FE(fx_rcon_execute, arginfo_fx_rcon_execute)
    PHP_FE(fx_rcon_ping, arginfo_fx_rcon_ping)
    PHP_FE_END
};

/* 模块初始化 */
PHP_MINIT_FUNCTION(fivem_rcon) {
    le_fx_rcon = zend_register_list_destructors_ex(fx_rcon_dtor, NULL, "FiveM Rcon Connection", module_number);
    return SUCCESS;
}

/* 模块信息 (用于 phpinfo) */
PHP_MINFO_FUNCTION(fivem_rcon) {
    php_info_print_table_start();
    php_info_print_table_header(2, "FiveM Rcon support", "enabled");
    php_info_print_table_row(2, "Extension Version", PHP_FIVEM_RCON_VERSION);
    php_info_print_table_end();
}

zend_module_entry fivem_rcon_module_entry = {
    STANDARD_MODULE_HEADER,
    "fivem_rcon",
    fivem_rcon_functions,
    PHP_MINIT(fivem_rcon),
    NULL,
    NULL,
    NULL,
    PHP_MINFO(fivem_rcon),
    PHP_FIVEM_RCON_VERSION,
    STANDARD_MODULE_PROPERTIES
};

#ifdef ZTS
ZEND_TSRMLS_CACHE_DEFINE()
#endif
ZEND_GET_MODULE(fivem_rcon)