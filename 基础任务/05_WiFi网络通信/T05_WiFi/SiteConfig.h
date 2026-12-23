#pragma once
// 【修改位置 2】要读取的网站。以 https://www.baidu.com/ 为例，分开填写域名和路径。
// 例如 https://example.org/news/index.html 对应 "example.org" 和 "/news/index.html"。
// SITE_HOST 不含 https://、端口和斜杠。SITE_PATH 以 / 开头，可包含已编码的查询参数。
// 若改用其他网站，核对 SiteCA.h 的根证书。支持 HTTPS 443 上的静态 UTF-8 标题和正文。
static const char SITE_HOST[] = "www.baidu.com";
static const char SITE_PATH[] = "/";
static const char SITE_LABEL[] = "BAIDU";  // 右侧按键名称（短英文），不影响访问地址
