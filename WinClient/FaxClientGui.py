#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Brooktrout SR140 Linux Async TCP JSON Fax Client (Windows GUI)
- Connects to tfax (TCP Port 9100 by default)
- Auto-generates fax_id in YYYYMMDDHHMMSS format (년월일시분초)
- Supports async ACK / RES / recovered pending result replay / PING / SYNC
"""

import json
import queue
import socket
import threading
import time
from datetime import datetime
import tkinter as tk
from tkinter import ttk, messagebox, scrolledtext


class FaxClientApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("BrktSipFax Windows Client (Async TCP JSON)")
        self.root.geometry("1040x720")
        self.root.minsize(920, 620)

        self.sock = None
        self.sock_lock = threading.Lock()
        self.connected = False
        self.recv_thread = None
        self.ui_queue = queue.Queue()
        self.row_map = {}  # fax_id -> treeview item id

        self._build_ui()
        self._refresh_fax_id()
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)
        self.root.after(100, self._poll_ui_queue)

    def _build_ui(self):
        pad = {"padx": 6, "pady": 4}

        # 1. 서버 연결 프레임
        conn_frame = ttk.LabelFrame(self.root, text="서버 연결 (Rocky Linux tfax)", padding=8)
        conn_frame.pack(fill="x", padx=10, pady=(10, 5))

        ttk.Label(conn_frame, text="서버 IP:").grid(row=0, column=0, sticky="w", **pad)
        self.var_ip = tk.StringVar(value="192.168.0.81")
        ttk.Entry(conn_frame, textvariable=self.var_ip, width=18).grid(row=0, column=1, **pad)

        ttk.Label(conn_frame, text="Port:").grid(row=0, column=2, sticky="w", **pad)
        self.var_port = tk.StringVar(value="9100")
        ttk.Entry(conn_frame, textvariable=self.var_port, width=8).grid(row=0, column=3, **pad)

        self.btn_connect = ttk.Button(conn_frame, text="접속 (Connect)", command=self.toggle_connect, width=16)
        self.btn_connect.grid(row=0, column=4, **pad)

        self.btn_ping = ttk.Button(conn_frame, text="PING", command=self.send_ping, state="disabled", width=10)
        self.btn_ping.grid(row=0, column=5, **pad)

        self.btn_sync = ttk.Button(conn_frame, text="미전송 결과 동기화 (SYNC)", command=self.send_sync, state="disabled", width=22)
        self.btn_sync.grid(row=0, column=6, **pad)

        self.lbl_status = ttk.Label(conn_frame, text="● 미연결", foreground="red", font=("맑은 고딕", 10, "bold"))
        self.lbl_status.grid(row=0, column=7, sticky="e", padx=12)
        conn_frame.columnconfigure(7, weight=1)

        # 2. 팩스 발송 입력 프레임
        req_frame = ttk.LabelFrame(self.root, text="팩스 발송 요청 입력", padding=8)
        req_frame.pack(fill="x", padx=10, pady=5)

        ttk.Label(req_frame, text="Fax Session ID (년월일시분초):").grid(row=0, column=0, sticky="w", **pad)
        self.var_fax_id = tk.StringVar()
        ttk.Entry(req_frame, textvariable=self.var_fax_id, width=22).grid(row=0, column=1, sticky="w", **pad)

        self.var_auto_id = tk.BooleanVar(value=True)
        ttk.Checkbutton(req_frame, text="발송 시 자동생성 (YYYYMMDDHHMMSS)", variable=self.var_auto_id).grid(
            row=0, column=2, columnspan=2, sticky="w", **pad
        )
        ttk.Button(req_frame, text="현재시각 갱신", command=self._refresh_fax_id, width=14).grid(row=0, column=4, sticky="w", **pad)

        ttk.Label(req_frame, text="발신자 번호 (caller_num):").grid(row=1, column=0, sticky="w", **pad)
        self.var_caller = tk.StringVar(value="0221821310")
        ttk.Entry(req_frame, textvariable=self.var_caller, width=22).grid(row=1, column=1, sticky="w", **pad)

        ttk.Label(req_frame, text="수신자 번호 (callee_num):").grid(row=1, column=2, sticky="w", **pad)
        self.var_callee = tk.StringVar(value="028645832")
        ttk.Entry(req_frame, textvariable=self.var_callee, width=24).grid(row=1, column=3, sticky="w", **pad)

        ttk.Label(req_frame, text="전송 시작 Page:").grid(row=1, column=4, sticky="w", **pad)
        self.var_start_page = tk.StringVar(value="1")
        ttk.Entry(req_frame, textvariable=self.var_start_page, width=8).grid(row=1, column=5, sticky="w", **pad)

        ttk.Label(req_frame, text="팩스 이미지 (tiff_file):").grid(row=2, column=0, sticky="w", **pad)
        self.var_tiff = tk.StringVar(value="200.tif")
        ttk.Entry(req_frame, textvariable=self.var_tiff, width=54).grid(row=2, column=1, columnspan=3, sticky="we", **pad)

        self.btn_send = ttk.Button(req_frame, text="팩스 발송 요청 (REQ)", command=self.send_fax_request, state="disabled", width=22)
        self.btn_send.grid(row=2, column=4, columnspan=2, sticky="e", **pad)

        # 3. 발송 상태 및 결과 테이블
        res_frame = ttk.LabelFrame(self.root, text="실시간 발송 상태 및 결과 (비동기 ACK / RES / 복구 결과)", padding=8)
        res_frame.pack(fill="both", expand=True, padx=10, pady=5)

        cols = ("fax_id", "callee", "status", "recovered", "ch", "pages", "remote_id", "media_speed", "duration", "detail")
        self.tree = ttk.Treeview(res_frame, columns=cols, show="headings", height=10)
        headers = {
            "fax_id": ("Fax Session ID", 130),
            "callee": ("수신번호", 110),
            "status": ("상태", 85),
            "recovered": ("복구", 45),
            "ch": ("CH", 40),
            "pages": ("페이지", 65),
            "remote_id": ("상대방 CSI", 110),
            "media_speed": ("미디어 / 속도 / ECM", 160),
            "duration": ("소요(초)", 65),
            "detail": ("상세 결과 / 오류 메시지", 210),
        }
        for col, (text, width) in headers.items():
            self.tree.heading(col, text=text)
            self.tree.column(col, width=width, anchor="center" if col not in ("detail",) else "w")

        vsb = ttk.Scrollbar(res_frame, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=vsb.set)
        self.tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")

        # 상태별 색상 태그
        self.tree.tag_configure("QUEUED", background="#eef5ff")
        self.tree.tag_configure("SUCCESS", background="#e8f8ec")
        self.tree.tag_configure("PARTIAL", background="#fff8e1")
        self.tree.tag_configure("FAIL", background="#fdecea")
        self.tree.tag_configure("REJECTED", background="#fdecea")

        # 4. Raw JSON 송수신 로그창
        log_frame = ttk.LabelFrame(self.root, text="송수신 JSON 로그", padding=6)
        log_frame.pack(fill="both", expand=False, padx=10, pady=(5, 10))

        self.txt_log = scrolledtext.ScrolledText(log_frame, height=9, font=("Consolas", 9), state="disabled")
        self.txt_log.pack(fill="both", expand=True)

        btn_bar = ttk.Frame(log_frame)
        btn_bar.pack(fill="x", pady=(4, 0))
        ttk.Button(btn_bar, text="로그 지우기", command=self._clear_log).pack(side="right")
        ttk.Button(btn_bar, text="결과 목록 지우기", command=self._clear_tree).pack(side="right", padx=6)

    def _now_session_id(self) -> str:
        return datetime.now().strftime("%Y%m%d%H%M%S")

    def _refresh_fax_id(self):
        self.var_fax_id.set(self._now_session_id())

    def _log(self, direction: str, msg: str):
        ts = datetime.now().strftime("%H:%M:%S.%f")[:-3]
        self.txt_log.configure(state="normal")
        self.txt_log.insert("end", f"[{ts}] {direction} {msg}\n")
        self.txt_log.see("end")
        self.txt_log.configure(state="disabled")

    def _clear_log(self):
        self.txt_log.configure(state="normal")
        self.txt_log.delete("1.0", "end")
        self.txt_log.configure(state="disabled")

    def _clear_tree(self):
        for item in self.tree.get_children():
            self.tree.delete(item)
        self.row_map.clear()

    def _set_connected_ui(self, is_conn: bool):
        self.connected = is_conn
        if is_conn:
            self.lbl_status.configure(text="● 연결됨", foreground="green")
            self.btn_connect.configure(text="연결 해제")
            self.btn_send.configure(state="normal")
            self.btn_ping.configure(state="normal")
            self.btn_sync.configure(state="normal")
        else:
            self.lbl_status.configure(text="● 미연결", foreground="red")
            self.btn_connect.configure(text="접속 (Connect)")
            self.btn_send.configure(state="disabled")
            self.btn_ping.configure(state="disabled")
            self.btn_sync.configure(state="disabled")

    def toggle_connect(self):
        if self.connected:
            self._disconnect()
            return

        ip = self.var_ip.get().strip()
        try:
            port = int(self.var_port.get().strip())
        except ValueError:
            messagebox.showerror("입력 오류", "Port는 숫자여야 합니다.")
            return

        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            s.settimeout(5.0)
            s.connect((ip, port))
            s.settimeout(None)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
        except Exception as e:
            messagebox.showerror("연결 실패", f"{ip}:{port} 연결 실패\n{e}")
            return

        with self.sock_lock:
            self.sock = s
        self._set_connected_ui(True)
        self._log("SYS", f"Connected to {ip}:{port}")

        self.recv_thread = threading.Thread(target=self._recv_loop, args=(s,), daemon=True)
        self.recv_thread.start()

    def _disconnect(self):
        with self.sock_lock:
            s = self.sock
            self.sock = None
        if s:
            try:
                s.shutdown(socket.SHUT_RDWR)
            except Exception:
                pass
            try:
                s.close()
            except Exception:
                pass
        if self.connected:
            self._set_connected_ui(False)
            self._log("SYS", "Disconnected")

    def _send_json(self, payload: dict):
        line = json.dumps(payload, ensure_ascii=False) + "\n"
        data = line.encode("utf-8")
        with self.sock_lock:
            if not self.sock:
                messagebox.showwarning("미연결", "먼저 서버에 접속하세요.")
                return False
            try:
                self.sock.sendall(data)
            except Exception as e:
                self._log("ERR", f"Send failed: {e}")
                self.ui_queue.put(("DISCONNECT", None))
                return False
        self._log("TX ->", line.strip())
        return True

    def send_ping(self):
        self._send_json({"type": "PING"})

    def send_sync(self):
        self._send_json({"type": "SYNC"})

    def send_fax_request(self):
        if self.var_auto_id.get():
            fax_id = self._now_session_id()
            # 같은 초에 연속 발송 시 중복 방지
            if fax_id in self.row_map:
                suffix = 1
                while f"{fax_id}_{suffix}" in self.row_map:
                    suffix += 1
                fax_id = f"{fax_id}_{suffix}"
            self.var_fax_id.set(fax_id)
        else:
            fax_id = self.var_fax_id.get().strip()

        caller = self.var_caller.get().strip()
        callee = self.var_callee.get().strip()
        tiff_file = self.var_tiff.get().strip()
        start_page_str = self.var_start_page.get().strip()

        if not fax_id or not caller or not callee or not tiff_file:
            messagebox.showwarning("입력 오류", "Fax Session ID, 발신자 번호, 수신자 번호, 팩스 이미지 이름은 필수입니다.")
            return

        try:
            start_page = int(start_page_str)
            if start_page < 1:
                raise ValueError()
        except ValueError:
            messagebox.showwarning("입력 오류", "전송 시작 Page는 1 이상의 정수여야 합니다.")
            return

        req = {
            "type": "REQ",
            "fax_id": fax_id,
            "caller_num": caller,
            "callee_num": callee,
            "tiff_file": tiff_file,
            "start_page": start_page,
        }
        if self._send_json(req):
            self._upsert_row(
                fax_id=fax_id,
                callee=callee,
                status="SENDING_REQ",
                recovered="",
                ch="",
                pages=f"start:{start_page}",
                remote_id="",
                media_speed="",
                duration="",
                detail=tiff_file,
                tag="QUEUED",
            )

    def _upsert_row(self, fax_id, callee, status, recovered, ch, pages, remote_id, media_speed, duration, detail, tag):
        values = (fax_id, callee, status, recovered, ch, pages, remote_id, media_speed, duration, detail)
        if fax_id in self.row_map:
            item_id = self.row_map[fax_id]
            if callee == "":
                old_vals = self.tree.item(item_id, "values")
                if old_vals and len(old_vals) > 1:
                    values = (fax_id, old_vals[1], status, recovered, ch, pages, remote_id, media_speed, duration, detail)
            self.tree.item(item_id, values=values, tags=(tag,))
        else:
            item_id = self.tree.insert("", 0, values=values, tags=(tag,))
            self.row_map[fax_id] = item_id

    def _recv_loop(self, sock: socket.socket):
        buf = b""
        while True:
            try:
                chunk = sock.recv(4096)
                if not chunk:
                    break
                buf += chunk
                while b"\n" in buf:
                    raw_line, buf = buf.split(b"\n", 1)
                    line = raw_line.decode("utf-8", errors="replace").strip()
                    if line:
                        self.ui_queue.put(("LINE", line))
            except Exception:
                break
        self.ui_queue.put(("DISCONNECT", None))

    def _handle_server_line(self, line: str):
        self._log("RX <-", line)
        try:
            data = json.loads(line)
        except Exception as e:
            self._log("ERR", f"Invalid JSON: {e}")
            return

        msg_type = str(data.get("type", "")).upper()
        if msg_type == "PONG":
            return

        if msg_type == "ACK":
            fax_id = str(data.get("fax_id", ""))
            status = str(data.get("status", "UNKNOWN"))
            err_code = data.get("err_code", 0)
            err_msg = str(data.get("err_msg", ""))
            detail = "OK" if status == "QUEUED" else f"[{err_code}] {err_msg}"
            self._upsert_row(
                fax_id=fax_id,
                callee="",
                status=status,
                recovered="",
                ch="",
                pages="",
                remote_id="",
                media_speed="",
                duration="",
                detail=detail,
                tag=status if status in ("QUEUED", "REJECTED") else "FAIL",
            )
            return

        if msg_type == "RES":
            fax_id = str(data.get("fax_id", ""))
            result = str(data.get("result", "FAIL"))
            recovered = "Y" if int(data.get("recovered", 0)) else ""
            ch = str(data.get("channel", ""))
            sent_p = data.get("sent_pages", 0)
            total_p = data.get("total_pages", 0)
            pages = f"{sent_p}/{total_p}"
            remote_id = str(data.get("remote_id", ""))
            media = str(data.get("media_type", ""))
            speed = str(data.get("speed", ""))
            ecm = data.get("ecm", 0)
            fmt = str(data.get("format", ""))
            media_speed = " / ".join([x for x in (media, speed, fmt, f"ECM:{ecm}" if ecm else "") if x])
            duration = str(data.get("duration_sec", 0))

            err_code = data.get("err_code", 0)
            err_msg = str(data.get("err_msg", ""))
            sip_cause = data.get("sip_cause", 0)
            t30_hangup = str(data.get("t30_hangup", ""))
            detail_parts = []
            if err_msg:
                detail_parts.append(f"[{err_code}] {err_msg}" if err_code else err_msg)
            if sip_cause:
                detail_parts.append(f"SIP:{sip_cause}")
            if t30_hangup:
                detail_parts.append(t30_hangup)
            detail = " | ".join(detail_parts)

            self._upsert_row(
                fax_id=fax_id,
                callee="",
                status=result,
                recovered=recovered,
                ch=ch,
                pages=pages,
                remote_id=remote_id,
                media_speed=media_speed,
                duration=duration,
                detail=detail,
                tag=result if result in ("SUCCESS", "PARTIAL", "FAIL") else "FAIL",
            )

    def _poll_ui_queue(self):
        try:
            while True:
                ev, payload = self.ui_queue.get_nowait()
                if ev == "LINE":
                    self._handle_server_line(payload)
                elif ev == "DISCONNECT":
                    self._disconnect()
        except queue.Empty:
            pass
        self.root.after(100, self._poll_ui_queue)

    def _on_close(self):
        self._disconnect()
        self.root.destroy()


def main():
    root = tk.Tk()
    FaxClientApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
