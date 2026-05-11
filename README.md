# fivem_rcon

PHP 扩展：通过 **UDP** 与 [FiveM](https://fivem.net/) 服务器建立 **RCON** 连接，发送控制台命令并读取输出。

协议与常见 Source 系 RCON 类似（`\xFF\xFF\xFF\xFFrcon <password> <command>`），适用于已开启 RCON 的 FiveM 服务端。

## 功能

- `fx_rcon_connect`：连接指定主机与端口，返回连接资源
- `fx_rcon_execute`：执行命令并聚合多包 UDP 响应为字符串
- `fx_rcon_ping`：轻量探测连接是否可用
- `fx_rcon_disconnect`：关闭连接并释放资源（请求结束或脚本结束时也会自动释放）

## 要求

- PHP **8.0** 或更高版本（需已安装对应 **开发头文件**，以便编译扩展）
- 具备 C 编译器与 `phpize`、`php-config`（随 PHP 开发包提供）
- 能访问 FiveM 服务器的 RCON **UDP** 端口（防火墙与 `txAdmin`/server.cfg 中的 RCON 配置需一致）

## 安装

在扩展源码目录中执行（Linux / macOS 常见流程）：

```bash
phpize
./configure --with-php-config=/path/to/php-config
make
sudo make install
```

若需显式关闭扩展（默认通常为启用），可使用：

```bash
./configure --disable-fivem_rcon --with-php-config=/path/to/php-config
```

安装完成后，在 `php.ini` 中加入：

```ini
extension=fivem_rcon
```

（若安装为带版本后缀的 `.so` 文件名，请与实际 `extension_dir` 中的文件名一致。）

重启 PHP-FPM 或 Web 服务器后，执行 `php -m | grep fivem_rcon` 或查看 `phpinfo()` 中 **FiveM Rcon support** 是否为 **enabled**。

### Windows

需在对应 PHP 版本的 **官方 Windows 构建环境**（或兼容工具链）下，使用同版本的 `phpize`、`phpize.bat` 与 `configure` 生成工程并编译；具体步骤与所用 PHP 发行版一致，此处不展开。

## API

| 函数 | 说明 |
|------|------|
| `fx_rcon_connect(string $host, int $port, string $password, int $timeout = 10)` | 建立 UDP RCON 连接；`$timeout` 为超时秒数（默认 10）。成功返回连接 **resource**，失败返回 **`false`**（可能伴随 **`E_WARNING`**）。 |
| `fx_rcon_disconnect($conn)` | 关闭由 `fx_rcon_connect` 返回的资源；返回 **`true`**。 |
| `fx_rcon_execute($conn, string $command)` | 发送命令。成功返回 **`string`**（服务器输出），失败返回 **`false`**。 |
| `fx_rcon_ping($conn)` | 探测是否有响应；有则 **`true`**，否则 **`false`**。 |

当前扩展将连接句柄暴露为 **resource**；若需静态分析或 IDE 提示，可自行用类封装。

## 示例

```php
<?php

$conn = fx_rcon_connect('127.0.0.1', 30120, 'your_rcon_password', 10);
if ($conn === false) {
    exit("连接失败\n");
}

if (fx_rcon_ping($conn)) {
    echo "RCON 可达\n";
}

$out = fx_rcon_execute($conn, 'status');
if ($out !== false) {
    echo $out;
}

fx_rcon_disconnect($conn);
```

## 版本

扩展版本定义于头文件 `PHP_FIVEM_RCON_VERSION`（当前为 **1.0.0**），与 `phpinfo()` 中 **Extension Version** 一致。

## 开发与测试

本仓库包含 PHP 测试运行器 `run-tests.php`。在已配置好 `php-config` 并完成 `configure` / `make` 后，可将 `.phpt` 测试放在 `tests/` 等目录并按 PHP 官方文档方式调用 `run-tests.php`。当前仓库若尚无 `.phpt` 文件，可自行补充。

## 许可证

本项目采用 [MIT License](LICENSE)。
