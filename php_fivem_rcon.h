#ifndef PHP_FIVEM_RCON_H
#define PHP_FIVEM_RCON_H

extern zend_module_entry fivem_rcon_module_entry;
#define phpext_fivem_rcon_ptr &fivem_rcon_module_entry

#define PHP_FIVEM_RCON_VERSION "1.0.0"

/* 定义保存 Rcon 连接信息的结构体 */
typedef struct _fx_rcon_t {
    php_stream *stream;
    char *password;
} fx_rcon_t;

#endif /* PHP_FIVEM_RCON_H */