"""Wio Terminal 任务 5 的电脑端：/wio.txt 验收资源、可选的百度首页中转和局域网双向消息控制台。

只监听调用者指定的一个局域网 IPv4；不映射磁盘目录、不执行命令、不写日志文件。
仅用 Python 3.8+ 标准库，Windows 10/11 的 python.org 安装即可。
安全边界：只接受私有网段/回环的客户端；消息只允许 1~32 个可见 ASCII 字符，
保存在内存中，退出即清空。仅在收到 /baidu 时访问固定的百度首页，禁止指定其他链接。
"""
from collections import deque
from html import escape
from html.parser import HTMLParser
from http.client import HTTPResponse, HTTPException
import ssl
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ipaddress
import json
from pathlib import Path
import secrets
import socket
import threading
import time
from urllib.parse import parse_qs

# 只服务局域网。127/8 用于同机自检，不会因绑定 0.0.0.0 而意外暴露到所有网卡。
NETWORKS = tuple(ipaddress.ip_network(n) for n in
                 ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "127.0.0.0/8"))
MAX_TEXT = 32          # 开发板一行最多显示 32 个 ASCII 字符
MAX_PENDING = 10       # 未取走的电脑→开发板消息上限，防止无限堆积
MAX_LOG = 60           # 浏览器和内存中保留的最近事件数
BASE_DIR = Path(__file__).resolve().parent
CONSOLE_FILE = BASE_DIR / "lan_console.html"


def local(addr):
    """判断来源或待绑定地址是否属于私有网段/回环。"""
    return any(ipaddress.ip_address(addr) in network for network in NETWORKS)


def clock_text():
    return time.strftime("%H:%M:%S")


def valid_text(text):
    """消息限制为可见 ASCII：LCD 默认点阵字体不含中文，控制字符也不能进入日志。"""
    return 0 < len(text) <= MAX_TEXT and all(32 <= ord(ch) <= 126 for ch in text)


class ChatState:
    """一份受互斥锁保护的会话状态，由 ThreadingHTTPServer 的所有请求线程共享。

    incoming 是等待板端轮询取走的队列；log 同时记录电脑发出的和板端回传的消息。
    status 让网页区分“仅提交到服务器”“板端已取走”“板端已显示并确认”。
    """

    def __init__(self):
        self.lock = threading.Lock()
        self.incoming = deque()
        self.log = deque(maxlen=MAX_LOG)
        self.next_id = 1

    def _entry(self, source, text, status):
        item = {"id": self.next_id, "source": source, "text": text,
                "status": status, "time": clock_text()}
        self.next_id += 1
        self.log.append(item)
        return item

    def send_from_pc(self, text):
        if not valid_text(text):
            raise ValueError(f"请输入 1~{MAX_TEXT} 个可见 ASCII 字符。")
        with self.lock:
            if len(self.incoming) >= MAX_PENDING:
                raise OverflowError("待取走消息已达上限，请等开发板轮询后再发。")
            item = self._entry("pc", text, "queued")
            self.incoming.append((item["id"], text))
            return item["id"]

    def take_for_board(self):
        """弹出最早一条待取消息；GET 已把消息交给开发板，所以先标 delivered。"""
        with self.lock:
            if not self.incoming:
                return None
            msg_id, text = self.incoming.popleft()
            self._set_status(msg_id, "delivered")
            return {"id": msg_id, "text": text}

    def acknowledge_board(self, msg_id):
        """板端显示后再确认；仅改变已有电脑消息的状态，不创建新消息。"""
        with self.lock:
            return self._set_status(msg_id, "confirmed", only_source="pc")

    def send_from_board(self, text):
        if not valid_text(text):
            raise ValueError(f"消息必须为 1~{MAX_TEXT} 个可见 ASCII 字符。")
        with self.lock:
            item = self._entry("board", text, "received")
            return item["id"]

    def _set_status(self, msg_id, status, only_source=None):
        for item in self.log:
            if item["id"] == msg_id and (only_source is None or item["source"] == only_source):
                item["status"] = status
                return True
        return False

    def snapshot(self):
        with self.lock:
            return [dict(item) for item in self.log]


class FrontPage(HTMLParser):
    """只摘取网页标题和正文中的短文本。忽略脚本、样式和表单，不转发原始网页或 Cookie。"""
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.inside = self.skip = ""
        self.title = []
        self.body = []
        self.description = ""

    def handle_starttag(self, tag, attrs):
        if self.skip:
            return
        if tag in ("script", "style", "template", "noscript"):
            self.skip = tag
        elif tag in ("title", "body"):
            self.inside = tag
        elif tag == "meta":
            fields = dict(attrs)
            if (fields.get("name") or "").lower() == "description":
                self.description = fields.get("content") or ""

    def handle_endtag(self, tag):
        if tag == self.skip:
            self.skip = ""
        elif not self.skip and tag == self.inside:
            self.inside = ""

    def handle_data(self, data):
        text = " ".join(data.split())
        if self.skip or not text:
            return
        if self.inside == "title":
            self.title.append(text)
        elif self.inside == "body" and len(self.body) < 9:
            self.body.append(text)


def baidu_page():
    """手动备用功能。电脑校验证书并实时读取百度首页，只把精简文本发回同一局域网的板子。"""
    # 固定目标，不接受客户端指定地址，不跟随跳转。请求头与板子直连时一致。
    host = "www.baidu.com"
    context = ssl.create_default_context()
    with socket.create_connection((host, 443), timeout=8) as tcp:
        with context.wrap_socket(tcp, server_hostname=host) as tls:
            tls.sendall(b"GET / HTTP/1.0\r\nHost: www.baidu.com\r\n"
                        b"Accept-Encoding: identity\r\nConnection: close\r\n\r\n")
            with HTTPResponse(tls) as result:
                result.begin()
                if result.status != 200:
                    raise ValueError("Baidu HTTP error")
                page = FrontPage()
                page.feed(result.read(65536).decode("utf-8", errors="ignore"))
    title = " ".join(page.title).strip()
    body = " ".join(page.body).strip()
    if not title or not (body or page.description.strip()):
        raise ValueError("Missing title or text")
    # 返回固定格式，网页原有脚本和标签不进入板端。无正文时保留简介标记。
    return ('<head><title>' + escape(title[:70]) + '</title><meta name="description" content="'
            + escape(page.description[:90]) + '"></head><body>' + escape(body[:90]) + '</body>')


class Handler(BaseHTTPRequestHandler):
    server_version = "WioDemo"    # 不暴露 Python 版本等无关指纹
    sys_version = ""
    timeout = 5                   # 单连接最多等 5 秒，坏连接不会永久占线程

    def log_message(self, *args):
        pass                      # 改用结构化中文日志，避免默认日志泄露查询细节

    def _allowed(self):
        if not local(self.client_address[0]):
            self.send_error(403)
            return False
        return True

    def _reply(self, status, content_type, payload):
        """统一写响应。所有响应禁止缓存、连接关闭，板端逐次新建 TCP 最易理解。"""
        if isinstance(payload, str):
            payload = payload.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(payload)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(payload)

    def _read_text(self):
        """读取 URL 编码表单 text=...；限制请求体大小并只解析一个 text 字段。"""
        try:
            length = int(self.headers.get("Content-Length", ""))
        except ValueError:
            length = -1
        if length <= 0 or length > 512:
            self.send_error(411 if length <= 0 else 413)
            return None
        try:
            body = self.rfile.read(length).decode("ascii")
            fields = parse_qs(body, strict_parsing=True, max_num_fields=2)
            text = fields["text"][0]
        except (UnicodeDecodeError, ValueError, KeyError, IndexError):
            self.send_error(400)
            return None
        return text

    def do_GET(self):
        # do_GET 在任务 5 首次出现时说明过用途，这里只说明新增分支。
        if not self._allowed():
            return
        state = self.server.chat
        if self.path == "/baidu":
            try:
                result = baidu_page()
            except (OSError, ValueError, HTTPException):
                self._reply(502, "text/plain", "No Baidu page")
                return
            self._reply(200, "text/plain; charset=utf-8", result)
            print(f"{clock_text()}  GET /baidu  200  已读取百度首页", flush=True)
        elif self.path == "/wio.txt":
            # 验收主程序使用：每次生成新随机数，伪造固定 OK 无法通过核对。
            msg = f"WIO-OK {secrets.randbelow(1000000):06d}"
            payload = (msg + "\n").encode("ascii")
            self._reply(200, "text/plain; charset=us-ascii", payload)
            print(f"{clock_text()}  {self.client_address[0]}  GET /wio.txt  200  {msg}", flush=True)
        elif self.path == "/" or self.path == "/index.html":
            # 电脑浏览器打开控制台；页面本身不含秘密，只展示内存中的演示消息。
            try:
                page = CONSOLE_FILE.read_bytes()
            except OSError:
                self.send_error(500, "lan_console.html missing")
                return
            self._reply(200, "text/html; charset=utf-8", page)
        elif self.path == "/api/log":
            payload = json.dumps({"messages": state.snapshot()}, ensure_ascii=False)
            self._reply(200, "application/json; charset=utf-8", payload)
        elif self.path == "/api/board/incoming":
            # 可选双向消息：板端轮询。没有消息时也返回 200 + NONE，便于长期轮询。
            item = state.take_for_board()
            if item is None:
                self._reply(200, "text/plain; charset=us-ascii", "NONE\n")
            else:
                self._reply(200, "text/plain; charset=us-ascii",
                            f"MSG {item['id']} {item['text']}\n")
                print(f"{clock_text()}  {self.client_address[0]}  GET /api/board/incoming  200  "
                      f"给开发板 id={item['id']} \"{item['text']}\"", flush=True)
        else:
            self.send_error(404)

    def do_POST(self):
        if not self._allowed():
            return
        state = self.server.chat
        if self.path == "/api/pc/send":
            # 网页按钮触发：进入待取队列，网页随后轮询 /api/log 显示状态变化。
            text = self._read_text()
            if text is None:
                return
            try:
                msg_id = state.send_from_pc(text)
            except ValueError as exc:
                payload = json.dumps({"ok": False, "error": str(exc)}, ensure_ascii=False)
                self._reply(400, "application/json; charset=utf-8", payload)
                return
            except OverflowError as exc:
                payload = json.dumps({"ok": False, "error": str(exc)}, ensure_ascii=False)
                self._reply(429, "application/json; charset=utf-8", payload)
                return
            print(f"{clock_text()}  {self.client_address[0]}  POST /api/pc/send  "
                  f"id={msg_id} \"{text}\"", flush=True)
            self._reply(200, "application/json; charset=utf-8",
                        json.dumps({"ok": True, "id": msg_id}))
        elif self.path == "/api/board/ack":
            # 板端显示成功后回报编号；不改队列，只把网页状态升级为 confirmed。
            text = self._read_text()
            if text is None:
                return
            try:
                msg_id = int(text)
            except ValueError:
                self.send_error(400)
                return
            if not state.acknowledge_board(msg_id):
                self.send_error(404)
                return
            print(f"{clock_text()}  {self.client_address[0]}  POST /api/board/ack  "
                  f"id={msg_id} 开发板已确认", flush=True)
            self._reply(200, "text/plain; charset=us-ascii", "OK\n")
        elif self.path == "/api/board/outgoing":
            # 板端串口 SEND 命令触发：直接写入事件记录，网页下一次轮询即可看到。
            text = self._read_text()
            if text is None:
                return
            try:
                msg_id = state.send_from_board(text)
            except ValueError:
                self.send_error(400)
                return
            print(f"{clock_text()}  {self.client_address[0]}  POST /api/board/outgoing  "
                  f"200  id={msg_id} \"{text}\"", flush=True)
            self._reply(200, "text/plain; charset=us-ascii", "OK\n")
        else:
            self.send_error(404)


def main():
    # gethostbyname_ex 只枚举当前主机名解析到的地址，不保证列出多网卡全部地址；
    # 因此这里只是候选提示，最终以 ipconfig 中与开发板同一网段的电脑 IPv4 为准。
    candidates = sorted({ip for ip in socket.gethostbyname_ex(socket.gethostname())[2]
                         if local(ip) and not ip.startswith("127.")})
    print("请选与开发板在同一局域网的电脑 IPv4。可在 ipconfig 中查看当前网卡。")
    if candidates:
        print("候选地址  " + "  ".join(candidates))
    address = input("电脑 IPv4（仅本机浏览器自检填 127.0.0.1）> ").strip()
    ip = str(ipaddress.IPv4Address(address))
    if not local(ip):
        raise ValueError("请选择 10.x、172.16-31.x、192.168.x 或本机回环地址。")
    with ThreadingHTTPServer((ip, 8080), Handler) as server:
        server.chat = ChatState()     # 每个服务进程新会话；不保存到磁盘
        print(f"验收资源  http://{ip}:8080/wio.txt  （每次刷新生成新随机码）")
        print(f"百度备用模式  串口发送 PC {ip}，使用开发板直连时不需要本服务。")
        print(f"消息控制台  http://{ip}:8080/  （电脑浏览器打开）")
        print(f"板端第 1 行只填 {ip}。按 Ctrl+C 退出。")
        if ip.startswith("127."):
            print("回环地址仅供电脑自检，手机与开发板实测需改用电脑的局域网地址。")
        server.serve_forever()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\n服务已停止。")
    except (OSError, ValueError) as exc:
        print(f"启动失败，请核对电脑网卡 IPv4 和端口 8080 是否可用。{exc}")
        raise SystemExit(1)
