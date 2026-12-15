#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Smart Fax Manager - Brooktrout SR140 Async TCP JSON Client (Windows Dark Dashboard UI)
- Dark Navy Enterprise Dashboard style (pure Python tkinter, zero external dependencies)
- Connects to Rocky Linux tfax (TCP Port 9100 by default)
- Auto-generates fax_id in YYYYMMDDHHMMSS format (년월일시분초)
- Supports async REQ / ACK / RES / recovered pending result replay / PING / SYNC
"""

import json
import os
import queue
import socket
import threading
import time
from datetime import datetime
import tkinter as tk
from tkinter import ttk, messagebox, scrolledtext


# =============================================================================
# Theme Palette (Dark Navy Enterprise Dashboard)
# =============================================================================
BG_ROOT       = "#070c18"
BG_SIDEBAR    = "#0b1224"
BG_HEADER     = "#0c1428"
BG_CARD       = "#101a30"
BG_CARD_ALT   = "#13203b"
BG_INPUT      = "#0b1324"
BORDER_CARD   = "#1e3256"
BORDER_SUBTLE = "#172540"

ACCENT_BLUE   = "#2563eb"
ACCENT_BLUE_L = "#3b82f6"
ACCENT_GREEN  = "#22c55e"
ACCENT_PURPLE = "#7c3aed"
ACCENT_AMBER  = "#d97706"
ACCENT_RED    = "#ef4444"
ACCENT_CYAN   = "#06b6d4"

TXT_PRIMARY   = "#f1f5f9"
TXT_SECONDARY = "#94a3b8"
TXT_MUTED     = "#64748b"

FONT_MAIN     = "맑은 고딕"
FONT_MONO     = "Consolas"


class DarkCard(tk.Frame):
    """Dark navy rounded-feel bordered container card."""
    def __init__(self, parent, **kwargs):
        bg = kwargs.pop("bg", BG_CARD)
        super().__init__(
            parent,
            bg=bg,
            highlightbackground=BORDER_CARD,
            highlightthickness=1,
            bd=0,
            **kwargs,
        )


class SmartFaxManagerApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("Smart Fax Manager — BrktSipFax Async TCP Client")
        self.root.geometry("1280x820")
        self.root.minsize(1100, 720)
        self.root.configure(bg=BG_ROOT)

        # Network & State
        self.sock = None
        self.sock_lock = threading.Lock()
        self.connected = False
        self.recv_thread = None
        self.ui_queue = queue.Queue()

        # Data stores
        self.row_map = {}          # fax_id -> dict(values, tag)
        self.events = []           # list of (color, badge, text, ts)
        self.channel_states = {    # ch_num (1..6) -> dict(state, fax_id, start_ts)
            i: {"state": "Idle", "fax_id": "", "start_ts": None}
            for i in range(1, 7)
        }
        self.stats = {
            "total": 0,
            "inbound": 0,
            "success": 0,
            "partial": 0,
            "fail": 0,
            "queued": 0,
            "recovered": 0,
        }

        # Shared input variables
        self.var_ip         = tk.StringVar(value="192.168.0.81")
        self.var_port       = tk.StringVar(value="9100")
        self.var_fax_id     = tk.StringVar()
        self.var_auto_id    = tk.BooleanVar(value=True)
        self.var_caller     = tk.StringVar(value="0221821310")
        self.var_callee     = tk.StringVar(value="028645832")
        self.var_tiff       = tk.StringVar(value="200.tif")
        self.var_start_page = tk.StringVar(value="1")

        self.active_page = "Dashboard"
        self.nav_buttons = {}
        self.pages = {}

        self._configure_ttk_styles()
        self._build_layout()
        self._refresh_fax_id()
        self._redraw_kpis()
        self._redraw_channels()
        self._redraw_gauge()

        self.root.protocol("WM_DELETE_WINDOW", self._on_close)
        self.root.after(100, self._poll_ui_queue)
        self.root.after(1000, self._tick_channel_timers)

    # -------------------------------------------------------------------------
    # TTK Dark Styling
    # -------------------------------------------------------------------------
    def _configure_ttk_styles(self):
        style = ttk.Style(self.root)
        try:
            style.theme_use("clam")
        except Exception:
            pass

        style.configure(
            "Dark.Treeview",
            background=BG_CARD,
            foreground=TXT_PRIMARY,
            fieldbackground=BG_CARD,
            borderwidth=0,
            rowheight=28,
            font=(FONT_MAIN, 9),
        )
        style.configure(
            "Dark.Treeview.Heading",
            background="#15223d",
            foreground=TXT_SECONDARY,
            relief="flat",
            borderwidth=0,
            font=(FONT_MAIN, 9, "bold"),
        )
        style.map(
            "Dark.Treeview",
            background=[("selected", "#1d3560")],
            foreground=[("selected", "#ffffff")],
        )
        style.configure(
            "Dark.Vertical.TScrollbar",
            background="#1a2947",
            troughcolor=BG_CARD,
            borderwidth=0,
            arrowcolor=TXT_SECONDARY,
        )

    # -------------------------------------------------------------------------
    # Main Shell Layout (Left Sidebar + Top Header + Content Pages)
    # -------------------------------------------------------------------------
    def _build_layout(self):
        # Left Sidebar
        self.sidebar = tk.Frame(self.root, bg=BG_SIDEBAR, width=210, highlightbackground=BORDER_SUBTLE, highlightthickness=1)
        self.sidebar.pack(side="left", fill="y")
        self.sidebar.pack_propagate(False)
        self._build_sidebar()

        # Right Main Area
        self.main_area = tk.Frame(self.root, bg=BG_ROOT)
        self.main_area.pack(side="left", fill="both", expand=True)

        # Top Header Bar
        self.header = tk.Frame(self.main_area, bg=BG_HEADER, height=58, highlightbackground=BORDER_SUBTLE, highlightthickness=1)
        self.header.pack(fill="x")
        self.header.pack_propagate(False)
        self._build_header()

        # Content Container
        self.content = tk.Frame(self.main_area, bg=BG_ROOT)
        self.content.pack(fill="both", expand=True, padx=14, pady=12)

        # Build pages
        self.pages["Dashboard"] = self._build_dashboard_page(self.content)
        self.pages["SendFax"]   = self._build_sendfax_page(self.content)
        self.pages["History"]   = self._build_history_page(self.content)
        self.pages["Logs"]      = self._build_logs_page(self.content)
        self.pages["Settings"]  = self._build_settings_page(self.content)

        self._switch_page("Dashboard")

    def _build_sidebar(self):
        # Brand Logo Area
        brand = tk.Frame(self.sidebar, bg=BG_SIDEBAR, height=74)
        brand.pack(fill="x", padx=14, pady=(14, 10))
        brand.pack_propagate(False)

        logo_cv = tk.Canvas(brand, width=38, height=38, bg=BG_SIDEBAR, highlightthickness=0)
        logo_cv.pack(side="left", pady=4)
        # Signal wave bars (matching reference style)
        bars = [(4, 14, 24, "#3b82f6"), (11, 8, 30, "#60a5fa"), (18, 4, 34, "#38bdf8"), (25, 10, 28, "#3b82f6"), (32, 15, 23, "#1d4ed8")]
        for x, y1, y2, col in bars:
            logo_cv.create_line(x, y1, x, y2, fill=col, width=4, capstyle="round")

        title_box = tk.Frame(brand, bg=BG_SIDEBAR)
        title_box.pack(side="left", padx=(8, 0))
        tk.Label(title_box, text="Smart", bg=BG_SIDEBAR, fg=TXT_PRIMARY, font=(FONT_MAIN, 12, "bold")).pack(anchor="w")
        tk.Label(title_box, text="Fax Manager", bg=BG_SIDEBAR, fg="#60a5fa", font=(FONT_MAIN, 10, "bold")).pack(anchor="w")

        # Navigation Items
        nav_items = [
            ("Dashboard", "⊞", "Dashboard"),
            ("SendFax",   "📤", "팩스 발송"),
            ("History",   "📋", "발송 이력 / 결과"),
            ("Logs",      "🖹", "JSON 로그"),
            ("Settings",  "⚙", "서버 설정"),
        ]
        for key, icon, label in nav_items:
            btn = tk.Button(
                self.sidebar,
                text=f"  {icon}   {label}",
                anchor="w",
                bg=BG_SIDEBAR,
                fg=TXT_SECONDARY,
                activebackground="#1d4ed8",
                activeforeground="#ffffff",
                relief="flat",
                bd=0,
                font=(FONT_MAIN, 10),
                padx=12,
                pady=10,
                cursor="hand2",
                command=lambda k=key: self._switch_page(k),
            )
            btn.pack(fill="x", padx=10, pady=3)
            self.nav_buttons[key] = btn

        # Footer
        footer = tk.Frame(self.sidebar, bg=BG_SIDEBAR)
        footer.pack(side="bottom", fill="x", padx=14, pady=14)
        tk.Label(footer, text="© 2026 Smart Fax Manager", bg=BG_SIDEBAR, fg=TXT_MUTED, font=(FONT_MAIN, 8)).pack(anchor="w")
        tk.Label(footer, text="BrktSipFax v2.0.0", bg=BG_SIDEBAR, fg=TXT_MUTED, font=(FONT_MONO, 8)).pack(anchor="w")

    def _build_header(self):
        self.lbl_page_title = tk.Label(
            self.header, text="☰   Dashboard", bg=BG_HEADER, fg=TXT_PRIMARY, font=(FONT_MAIN, 13, "bold")
        )
        self.lbl_page_title.pack(side="left", padx=18)

        # Right side connection toolbar
        right = tk.Frame(self.header, bg=BG_HEADER)
        right.pack(side="right", padx=14)

        self.lbl_conn_badge = tk.Label(
            right,
            text=" ● 미연결 ",
            bg="#2b1420",
            fg=ACCENT_RED,
            font=(FONT_MAIN, 9, "bold"),
            padx=8,
            pady=4,
        )
        self.lbl_conn_badge.pack(side="left", padx=(0, 10))

        self._make_entry(right, self.var_ip, width=14).pack(side="left", padx=3)
        tk.Label(right, text=":", bg=BG_HEADER, fg=TXT_MUTED, font=(FONT_MONO, 10)).pack(side="left")
        self._make_entry(right, self.var_port, width=6).pack(side="left", padx=(3, 8))

        self.btn_connect = self._make_btn(right, "접속", ACCENT_BLUE, self.toggle_connect, width=9)
        self.btn_connect.pack(side="left", padx=3)

        self.btn_ping = self._make_btn(right, "PING", "#1e293b", self.send_ping, width=7, state="disabled")
        self.btn_ping.pack(side="left", padx=3)

        self.btn_sync = self._make_btn(right, "SYNC 복구", "#1e293b", self.send_sync, width=10, state="disabled")
        self.btn_sync.pack(side="left", padx=3)

    def _switch_page(self, key: str):
        self.active_page = key
        titles = {
            "Dashboard": "☰   Dashboard",
            "SendFax":   "☰   팩스 발송 (Send Fax)",
            "History":   "☰   발송 이력 / 결과",
            "Logs":      "☰   송수신 JSON 로그",
            "Settings":  "☰   서버 연결 설정",
        }
        self.lbl_page_title.configure(text=titles.get(key, key))

        for k, frame in self.pages.items():
            if k == key:
                frame.pack(fill="both", expand=True)
            else:
                frame.pack_forget()

        for k, btn in self.nav_buttons.items():
            if k == key:
                btn.configure(bg=ACCENT_BLUE, fg="#ffffff", font=(FONT_MAIN, 10, "bold"))
            else:
                btn.configure(bg=BG_SIDEBAR, fg=TXT_SECONDARY, font=(FONT_MAIN, 10))

    # -------------------------------------------------------------------------
    # UI Helper Widgets
    # -------------------------------------------------------------------------
    def _make_entry(self, parent, textvariable, width=18):
        return tk.Entry(
            parent,
            textvariable=textvariable,
            width=width,
            bg=BG_INPUT,
            fg=TXT_PRIMARY,
            insertbackground=TXT_PRIMARY,
            relief="flat",
            highlightbackground=BORDER_CARD,
            highlightcolor=ACCENT_BLUE_L,
            highlightthickness=1,
            font=(FONT_MONO, 9),
        )

    def _make_btn(self, parent, text, bg, cmd, width=12, state="normal"):
        return tk.Button(
            parent,
            text=text,
            bg=bg,
            fg="#ffffff",
            activebackground=ACCENT_BLUE_L,
            activeforeground="#ffffff",
            disabledforeground="#475569",
            relief="flat",
            bd=0,
            width=width,
            pady=5,
            font=(FONT_MAIN, 9, "bold"),
            cursor="hand2",
            state=state,
            command=cmd,
        )

    def _draw_circle_icon(self, parent, color, symbol, size=42):
        cv = tk.Canvas(parent, width=size, height=size, bg=BG_CARD, highlightthickness=0)
        cv.create_oval(2, 2, size - 2, size - 2, fill=color, outline="")
        cv.create_text(size // 2, size // 2, text=symbol, fill="#ffffff", font=(FONT_MAIN, 14, "bold"))
        return cv

    # -------------------------------------------------------------------------
    # Page 1: Dashboard (Mirrors reference dark dashboard screenshot)
    # -------------------------------------------------------------------------
    def _build_dashboard_page(self, parent):
        page = tk.Frame(parent, bg=BG_ROOT)

        # --- Row 1: 4 KPI Cards ---
        kpi_row = tk.Frame(page, bg=BG_ROOT)
        kpi_row.pack(fill="x", pady=(0, 10))
        for i in range(4):
            kpi_row.columnconfigure(i, weight=1, uniform="kpi")

        self.kpi_widgets = {}
        kpi_defs = [
            ("total",   "오늘 발송 요청",  ACCENT_BLUE,   "📠", "0건",   "대기 0건"),
            ("success", "발송 성공",       ACCENT_GREEN,  "✓",  "0건",   "성공률 0%"),
            ("fail",    "실패 / 복구",     ACCENT_PURPLE, "!",  "0건",   "복구 0건"),
            ("server",  "서버 연동 상태",  ACCENT_AMBER,  "⚡", "OFF",   "192.168.0.81:9100"),
        ]
        for idx, (k, title, color, icon, val, sub) in enumerate(kpi_defs):
            card = DarkCard(kpi_row, padx=14, pady=12)
            card.grid(row=0, column=idx, sticky="nsew", padx=(0 if idx == 0 else 8, 0))

            tk.Label(card, text=title, bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 9, "bold")).pack(anchor="w")
            mid = tk.Frame(card, bg=BG_CARD)
            mid.pack(fill="x", pady=(8, 4))

            self._draw_circle_icon(mid, color, icon, size=42).pack(side="left", padx=(0, 12))
            v_box = tk.Frame(mid, bg=BG_CARD)
            v_box.pack(side="left", fill="x", expand=True)
            lbl_val = tk.Label(v_box, text=val, bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 18, "bold"))
            lbl_val.pack(anchor="w")
            lbl_sub = tk.Label(v_box, text=sub, bg=BG_CARD, fg=color if k != "server" else TXT_SECONDARY, font=(FONT_MAIN, 9))
            lbl_sub.pack(anchor="w")

            # Subtle progress bar for success card
            prog_cv = None
            if k == "success":
                prog_cv = tk.Canvas(card, height=6, bg=BG_CARD, highlightthickness=0)
                prog_cv.pack(fill="x", pady=(4, 0))

            self.kpi_widgets[k] = {"val": lbl_val, "sub": lbl_sub, "prog": prog_cv}

        # --- Row 2: Quick Fax Send Bar (Compact Dark Card) ---
        quick_card = DarkCard(page, padx=12, pady=10)
        quick_card.pack(fill="x", pady=(0, 10))

        tk.Label(quick_card, text="빠른 팩스 발송 (REQ)", bg=BG_CARD, fg="#60a5fa", font=(FONT_MAIN, 9, "bold")).grid(
            row=0, column=0, sticky="w", padx=(0, 10)
        )
        tk.Label(quick_card, text="Session ID:", bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 9)).grid(row=0, column=1, sticky="e", padx=4)
        self._make_entry(quick_card, self.var_fax_id, width=17).grid(row=0, column=2, padx=4)

        tk.Checkbutton(
            quick_card, text="자동(년월일시분초)", variable=self.var_auto_id,
            bg=BG_CARD, fg=TXT_SECONDARY, selectcolor=BG_INPUT, activebackground=BG_CARD,
            activeforeground=TXT_PRIMARY, font=(FONT_MAIN, 8)
        ).grid(row=0, column=3, padx=4)

        tk.Label(quick_card, text="발신:", bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 9)).grid(row=0, column=4, sticky="e", padx=4)
        self._make_entry(quick_card, self.var_caller, width=13).grid(row=0, column=5, padx=4)

        tk.Label(quick_card, text="수신:", bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 9)).grid(row=0, column=6, sticky="e", padx=4)
        self._make_entry(quick_card, self.var_callee, width=14).grid(row=0, column=7, padx=4)

        tk.Label(quick_card, text="TIFF:", bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 9)).grid(row=0, column=8, sticky="e", padx=4)
        self._make_entry(quick_card, self.var_tiff, width=14).grid(row=0, column=9, padx=4)

        tk.Label(quick_card, text="Page:", bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 9)).grid(row=0, column=10, sticky="e", padx=4)
        self._make_entry(quick_card, self.var_start_page, width=4).grid(row=0, column=11, padx=4)

        self.btn_quick_send = self._make_btn(quick_card, "팩스 발송", ACCENT_BLUE, self.send_fax_request, width=11, state="disabled")
        self.btn_quick_send.grid(row=0, column=12, padx=(10, 0))
        quick_card.columnconfigure(12, weight=1)

        # --- Row 3: 3-Column Middle (Channels | Recent Events | Success Gauge) ---
        mid_row = tk.Frame(page, bg=BG_ROOT)
        mid_row.pack(fill="x", pady=(0, 10))
        mid_row.columnconfigure(0, weight=5)
        mid_row.columnconfigure(1, weight=3)
        mid_row.columnconfigure(2, weight=3)

        # 3A: Real-time Channel Monitoring (Segmented LED Bars)
        ch_card = DarkCard(mid_row, padx=14, pady=12)
        ch_card.grid(row=0, column=0, sticky="nsew", padx=(0, 8))

        ch_hdr = tk.Frame(ch_card, bg=BG_CARD)
        ch_hdr.pack(fill="x", pady=(0, 6))
        tk.Label(ch_hdr, text="실시간 채널 모니터링", bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 10, "bold")).pack(side="left")
        tk.Label(ch_hdr, text="경과 시간", bg=BG_CARD, fg=TXT_MUTED, font=(FONT_MAIN, 8)).pack(side="right")

        self.cv_channels = tk.Canvas(ch_card, height=195, bg=BG_CARD, highlightthickness=0)
        self.cv_channels.pack(fill="both", expand=True)
        self.cv_channels.bind("<Configure>", lambda _e: self._redraw_channels())

        # 3B: Recent Events Feed
        ev_card = DarkCard(mid_row, padx=14, pady=12)
        ev_card.grid(row=0, column=1, sticky="nsew", padx=(0, 8))

        tk.Label(ev_card, text="최근 이벤트", bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 10, "bold")).pack(anchor="w", pady=(0, 6))
        self.ev_container = tk.Frame(ev_card, bg=BG_CARD)
        self.ev_container.pack(fill="both", expand=True)

        # 3C: Success Rate Arc Gauge
        gauge_card = DarkCard(mid_row, padx=14, pady=12)
        gauge_card.grid(row=0, column=2, sticky="nsew")

        tk.Label(gauge_card, text="발송 성공률 현황", bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 10, "bold")).pack(anchor="w")
        self.cv_gauge = tk.Canvas(gauge_card, height=195, bg=BG_CARD, highlightthickness=0)
        self.cv_gauge.pack(fill="both", expand=True)
        self.cv_gauge.bind("<Configure>", lambda _e: self._redraw_gauge())

        # --- Row 4: Real-time Results Table ---
        tbl_card = DarkCard(page, padx=12, pady=10)
        tbl_card.pack(fill="both", expand=True)

        tbl_hdr = tk.Frame(tbl_card, bg=BG_CARD)
        tbl_hdr.pack(fill="x", pady=(0, 6))
        tk.Label(tbl_hdr, text="실시간 발송 결과 (비동기 ACK / RES / 복구)", bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 10, "bold")).pack(side="left")
        self._make_btn(tbl_hdr, "목록 지우기", "#1e293b", self._clear_results, width=10).pack(side="right")

        self.tree_dash = self._create_result_treeview(tbl_card)

        return page

    def _create_result_treeview(self, parent):
        wrap = tk.Frame(parent, bg=BG_CARD)
        wrap.pack(fill="both", expand=True)

        cols = ("dir", "fax_id", "callee", "tiff", "status", "attempt", "recovered", "ch", "pages", "remote_id", "media_speed", "duration", "detail")
        tree = ttk.Treeview(wrap, columns=cols, show="headings", style="Dark.Treeview", height=8)
        headers = {
            "dir":         ("구분", 46),
            "fax_id":      ("Fax Session ID", 125),
            "callee":      ("상대/착신번호", 110),
            "tiff":        ("이미지 파일", 145),
            "status":      ("상태", 76),
            "attempt":     ("시도(성공여부)", 88),
            "recovered":   ("복구", 38),
            "ch":          ("CH", 34),
            "pages":       ("페이지", 54),
            "remote_id":   ("상대방 CSI", 95),
            "media_speed": ("미디어 / 속도 / ECM", 140),
            "duration":    ("소요(초)", 52),
            "detail":      ("상세 결과 / 실패 사유", 210),
        }
        for col, (text, width) in headers.items():
            tree.heading(col, text=text)
            tree.column(col, width=width, anchor="center" if col not in ("detail", "tiff") else "w")

        vsb = ttk.Scrollbar(wrap, orient="vertical", command=tree.yview, style="Dark.Vertical.TScrollbar")
        tree.configure(yscrollcommand=vsb.set)
        tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")

        tree.tag_configure("QUEUED",   foreground="#60a5fa")
        tree.tag_configure("SUCCESS",  foreground="#4ade80")
        tree.tag_configure("INBOUND",  foreground="#38bdf8")
        tree.tag_configure("PARTIAL",  foreground="#fbbf24")
        tree.tag_configure("FAIL",     foreground="#f87171")
        tree.tag_configure("REJECTED", foreground="#f87171")
        return tree

    # -------------------------------------------------------------------------
    # Page 2: Dedicated Send Fax Form
    # -------------------------------------------------------------------------
    def _build_sendfax_page(self, parent):
        page = tk.Frame(parent, bg=BG_ROOT)
        card = DarkCard(page, padx=24, pady=20)
        card.pack(fill="x", pady=(0, 12))

        tk.Label(card, text="팩스 발송 요청 (Async TCP JSON REQ)", bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 12, "bold")).grid(
            row=0, column=0, columnspan=4, sticky="w", pady=(0, 14)
        )

        fields = [
            ("Fax Session ID (년월일시분초):", self.var_fax_id, 28),
            ("발신자 번호 (caller_num):",     self.var_caller, 28),
            ("수신자 번호 (callee_num):",     self.var_callee, 28),
            ("팩스 이미지 (tiff_file):",      self.var_tiff,   44),
            ("전송 시작 페이지 (start_page):", self.var_start_page, 10),
        ]
        for idx, (label, var, w) in enumerate(fields, start=1):
            tk.Label(card, text=label, bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 10)).grid(
                row=idx, column=0, sticky="w", pady=7, padx=(0, 14)
            )
            self._make_entry(card, var, width=w).grid(row=idx, column=1, sticky="w", pady=7)

        tk.Checkbutton(
            card, text="발송 시 자동생성 (YYYYMMDDHHMMSS)", variable=self.var_auto_id,
            bg=BG_CARD, fg=TXT_SECONDARY, selectcolor=BG_INPUT, activebackground=BG_CARD,
            activeforeground=TXT_PRIMARY, font=(FONT_MAIN, 9)
        ).grid(row=1, column=2, sticky="w", padx=12)

        self._make_btn(card, "현재시각 갱신", "#1e293b", self._refresh_fax_id, width=14).grid(row=1, column=3, padx=6)

        self.btn_page_send = self._make_btn(card, "📤 팩스 발송 요청 (REQ)", ACCENT_BLUE, self.send_fax_request, width=24, state="disabled")
        self.btn_page_send.grid(row=6, column=1, sticky="w", pady=(14, 4))

        return page

    # -------------------------------------------------------------------------
    # Page 3: Full History Table
    # -------------------------------------------------------------------------
    def _build_history_page(self, parent):
        page = tk.Frame(parent, bg=BG_ROOT)
        card = DarkCard(page, padx=14, pady=12)
        card.pack(fill="both", expand=True)

        hdr = tk.Frame(card, bg=BG_CARD)
        hdr.pack(fill="x", pady=(0, 8))
        tk.Label(hdr, text="전체 발송 이력 및 결과", bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 11, "bold")).pack(side="left")
        self._make_btn(hdr, "목록 지우기", "#1e293b", self._clear_results, width=12).pack(side="right")

        self.tree_hist = self._create_result_treeview(card)
        return page

    # -------------------------------------------------------------------------
    # Page 4: Raw JSON Logs
    # -------------------------------------------------------------------------
    def _build_logs_page(self, parent):
        page = tk.Frame(parent, bg=BG_ROOT)
        card = DarkCard(page, padx=14, pady=12)
        card.pack(fill="both", expand=True)

        hdr = tk.Frame(card, bg=BG_CARD)
        hdr.pack(fill="x", pady=(0, 8))
        tk.Label(hdr, text="실시간 송수신 JSON 패킷 로그 (NDJSON)", bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 11, "bold")).pack(side="left")
        self._make_btn(hdr, "로그 지우기", "#1e293b", self._clear_log, width=12).pack(side="right")

        self.txt_log = scrolledtext.ScrolledText(
            card,
            bg="#070d1a",
            fg="#cbd5e1",
            insertbackground="#ffffff",
            font=(FONT_MONO, 9),
            relief="flat",
            bd=0,
            state="disabled",
        )
        self.txt_log.pack(fill="both", expand=True)
        self.txt_log.tag_configure("TX",  foreground="#60a5fa")
        self.txt_log.tag_configure("RX",  foreground="#4ade80")
        self.txt_log.tag_configure("ERR", foreground="#f87171")
        self.txt_log.tag_configure("SYS", foreground="#fbbf24")
        return page

    # -------------------------------------------------------------------------
    # Page 5: Settings
    # -------------------------------------------------------------------------
    def _build_settings_page(self, parent):
        page = tk.Frame(parent, bg=BG_ROOT)
        card = DarkCard(page, padx=24, pady=20)
        card.pack(fill="x")

        tk.Label(card, text="Rocky Linux tfax 서버 연결 설정", bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 12, "bold")).grid(
            row=0, column=0, columnspan=2, sticky="w", pady=(0, 12)
        )
        tk.Label(card, text="서버 IP 주소:", bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 10)).grid(row=1, column=0, sticky="w", pady=6, padx=(0, 14))
        self._make_entry(card, self.var_ip, width=24).grid(row=1, column=1, sticky="w", pady=6)

        tk.Label(card, text="TCP 포트:", bg=BG_CARD, fg=TXT_SECONDARY, font=(FONT_MAIN, 10)).grid(row=2, column=0, sticky="w", pady=6, padx=(0, 14))
        self._make_entry(card, self.var_port, width=10).grid(row=2, column=1, sticky="w", pady=6)

        tk.Label(
            card,
            text="※ 접속 시 서버(Recovery/pending_results.jsonl)에 쌓인 미전송·재기동 복구 결과를 자동으로 수신합니다.",
            bg=BG_CARD, fg=TXT_MUTED, font=(FONT_MAIN, 9)
        ).grid(row=3, column=0, columnspan=2, sticky="w", pady=(14, 0))
        return page

    # -------------------------------------------------------------------------
    # Canvas Visualizations (KPIs, Channel LEDs, Events, Arc Gauge)
    # -------------------------------------------------------------------------
    def _redraw_kpis(self):
        tot = self.stats["total"]
        suc = self.stats["success"]
        fail = self.stats["fail"] + self.stats["partial"]
        rate = int((suc * 100) / tot) if tot > 0 else 0

        self.kpi_widgets["total"]["val"].configure(text=f"{tot:,}건")
        self.kpi_widgets["total"]["sub"].configure(text=f"대기 {self.stats['queued']}건 · 수신 {self.stats['inbound']}건")

        self.kpi_widgets["success"]["val"].configure(text=f"{suc:,}건")
        self.kpi_widgets["success"]["sub"].configure(text=f"성공률 {rate}%")

        prog = self.kpi_widgets["success"]["prog"]
        if prog:
            prog.delete("all")
            w = max(prog.winfo_width(), 160)
            prog.create_rectangle(0, 1, w, 5, fill="#1e293b", outline="")
            fill_w = int(w * rate / 100)
            if fill_w > 0:
                prog.create_rectangle(0, 1, fill_w, 5, fill=ACCENT_GREEN, outline="")

        self.kpi_widgets["fail"]["val"].configure(text=f"{fail:,}건")
        self.kpi_widgets["fail"]["sub"].configure(text=f"복구 수신 {self.stats['recovered']}건")

        self.kpi_widgets["server"]["val"].configure(
            text="ONLINE" if self.connected else "OFFLINE",
            fg=ACCENT_GREEN if self.connected else ACCENT_RED,
        )
        self.kpi_widgets["server"]["sub"].configure(text=f"{self.var_ip.get()}:{self.var_port.get()}")

    def _redraw_channels(self):
        cv = self.cv_channels
        cv.delete("all")
        w = max(cv.winfo_width(), 440)
        row_h = 30
        now = time.time()

        for idx in range(1, 7):
            st = self.channel_states[idx]
            y = 16 + (idx - 1) * row_h
            state = st["state"]

            # Row divider
            if idx > 1:
                cv.create_line(0, y - 14, w, y - 14, fill="#16233d")

            # Channel label
            cv.create_text(8, y, text=f"CH{idx:02d}", anchor="w", fill=TXT_PRIMARY, font=(FONT_MONO, 9, "bold"))

            # Status dot & text
            if state == "Sending":
                dot_col, txt_col, bars_n, bar_col = ACCENT_GREEN, ACCENT_GREEN, 20, ACCENT_GREEN
            elif state == "Success":
                dot_col, txt_col, bars_n, bar_col = ACCENT_CYAN, ACCENT_CYAN, 24, ACCENT_CYAN
            elif state == "Error":
                dot_col, txt_col, bars_n, bar_col = ACCENT_RED, ACCENT_RED, 7, ACCENT_RED
            else:
                dot_col, txt_col, bars_n, bar_col = TXT_MUTED, TXT_MUTED, 10, "#2563eb"

            cv.create_oval(58, y - 4, 66, y + 4, fill=dot_col, outline="")
            cv.create_text(74, y, text=state, anchor="w", fill=txt_col, font=(FONT_MAIN, 9))

            # Segmented LED bar (matching reference screenshot)
            bar_x0 = 148
            max_bars = max(12, min(26, (w - 235) // 9))
            lit = min(bars_n, max_bars)
            for b in range(max_bars):
                bx = bar_x0 + b * 9
                col = bar_col if b < lit else "#172540"
                cv.create_rectangle(bx, y - 6, bx + 5, y + 6, fill=col, outline="")

            # Elapsed time
            elapsed_str = "-"
            if st["start_ts"] and state == "Sending":
                sec = int(now - st["start_ts"])
                elapsed_str = f"{sec // 3600:02d}:{(sec % 3600) // 60:02d}:{sec % 60:02d}"
            cv.create_text(w - 8, y, text=elapsed_str, anchor="e", fill=TXT_SECONDARY, font=(FONT_MONO, 9))

    def _redraw_gauge(self):
        cv = self.cv_gauge
        cv.delete("all")
        w = max(cv.winfo_width(), 220)
        cx = w // 2
        cy = 82
        r = 58

        tot = self.stats["total"]
        suc = self.stats["success"]
        fail = self.stats["fail"] + self.stats["partial"]
        rate = int((suc * 100) / tot) if tot > 0 else 0

        # Background arc (220 deg sweep)
        cv.create_arc(cx - r, cy - r, cx + r, cy + r, start=-20, extent=220, style="arc", outline="#1a2947", width=12)
        if rate > 0:
            extent = int(220 * rate / 100)
            cv.create_arc(cx - r, cy - r, cx + r, cy + r, start=200 - extent, extent=extent, style="arc", outline=ACCENT_BLUE_L, width=12)

        cv.create_text(cx, cy - 4, text=f"{rate}%", fill=TXT_PRIMARY, font=(FONT_MAIN, 20, "bold"))
        cv.create_text(cx, cy + 26, text=f"{suc} / {tot} 건 성공", fill="#60a5fa", font=(FONT_MAIN, 9))

        # Legend rows
        legend = [
            (ACCENT_GREEN, "성공", suc),
            (ACCENT_BLUE_L, "대기/진행", self.stats["queued"]),
            (ACCENT_RED, "실패/부분", fail),
        ]
        ly = 134
        for col, name, cnt in legend:
            cv.create_oval(24, ly - 4, 32, ly + 4, fill=col, outline="")
            cv.create_text(42, ly, text=name, anchor="w", fill=TXT_SECONDARY, font=(FONT_MAIN, 9))
            cv.create_text(w - 24, ly, text=str(cnt), anchor="e", fill=TXT_PRIMARY, font=(FONT_MONO, 9, "bold"))
            ly += 20

    def _push_event(self, color: str, badge: str, text: str):
        ts = datetime.now().strftime("%H:%M:%S")
        self.events.insert(0, (color, badge, text, ts))
        self.events = self.events[:6]
        self._redraw_events()

    def _redraw_events(self):
        for child in self.ev_container.winfo_children():
            child.destroy()

        for color, badge, text, ts in self.events:
            row = tk.Frame(self.ev_container, bg=BG_CARD)
            row.pack(fill="x", pady=4)

            dot = tk.Canvas(row, width=22, height=22, bg=BG_CARD, highlightthickness=0)
            dot.pack(side="left", padx=(0, 8))
            dot.create_oval(2, 2, 20, 20, fill=color, outline="")
            dot.create_text(11, 11, text=badge, fill="#ffffff", font=(FONT_MAIN, 8, "bold"))

            tk.Label(row, text=text, bg=BG_CARD, fg=TXT_PRIMARY, font=(FONT_MAIN, 9), anchor="w").pack(side="left", fill="x", expand=True)
            tk.Label(row, text=ts, bg=BG_CARD, fg=TXT_MUTED, font=(FONT_MONO, 8)).pack(side="right")

    def _tick_channel_timers(self):
        if any(st["state"] == "Sending" for st in self.channel_states.values()):
            self._redraw_channels()
        self.root.after(1000, self._tick_channel_timers)

    # -------------------------------------------------------------------------
    # Session ID & Logging
    # -------------------------------------------------------------------------
    def _now_session_id(self) -> str:
        return datetime.now().strftime("%Y%m%d%H%M%S")

    def _refresh_fax_id(self):
        self.var_fax_id.set(self._now_session_id())

    def _log(self, tag: str, msg: str):
        ts = datetime.now().strftime("%H:%M:%S.%f")[:-3]
        self.txt_log.configure(state="normal")
        self.txt_log.insert("end", f"[{ts}] {tag:<4} {msg}\n", tag)
        self.txt_log.see("end")
        self.txt_log.configure(state="disabled")

    def _clear_log(self):
        self.txt_log.configure(state="normal")
        self.txt_log.delete("1.0", "end")
        self.txt_log.configure(state="disabled")

    def _clear_results(self):
        for tree in (self.tree_dash, self.tree_hist):
            for item in tree.get_children():
                tree.delete(item)
        self.row_map.clear()
        for k in self.stats:
            self.stats[k] = 0
        self._redraw_kpis()
        self._redraw_gauge()

    # -------------------------------------------------------------------------
    # TCP Socket Logic (Async NDJSON)
    # -------------------------------------------------------------------------
    def _set_connected_ui(self, is_conn: bool):
        self.connected = is_conn
        if is_conn:
            self.lbl_conn_badge.configure(text=" ● 연결됨 ", bg="#0d2e22", fg=ACCENT_GREEN)
            self.btn_connect.configure(text="해제", bg="#dc2626")
            for b in (self.btn_ping, self.btn_sync, self.btn_quick_send, self.btn_page_send):
                b.configure(state="normal")
        else:
            self.lbl_conn_badge.configure(text=" ● 미연결 ", bg="#2b1420", fg=ACCENT_RED)
            self.btn_connect.configure(text="접속", bg=ACCENT_BLUE)
            for b in (self.btn_ping, self.btn_sync, self.btn_quick_send, self.btn_page_send):
                b.configure(state="disabled")
        self._redraw_kpis()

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
        self._push_event(ACCENT_GREEN, "C", f"서버 접속 ({ip}:{port})")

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
            self._push_event(ACCENT_RED, "X", "서버 연결 해제")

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
        self._log("TX", line.strip())
        return True

    def send_ping(self):
        self._send_json({"type": "PING"})

    def send_sync(self):
        self._send_json({"type": "SYNC"})
        self._push_event(ACCENT_AMBER, "S", "미전송 결과 동기화 요청 (SYNC)")

    def send_fax_request(self):
        if self.var_auto_id.get():
            fax_id = self._now_session_id()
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
            messagebox.showwarning("입력 오류", "Fax Session ID, 발신번호, 수신번호, TIFF 파일명은 필수입니다.")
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
            self.stats["total"] += 1
            self.stats["queued"] += 1
            self.channel_states[1] = {"state": "Sending", "fax_id": fax_id, "start_ts": time.time()}
            self._upsert_row(
                "송신", fax_id, callee, os.path.basename(tiff_file), "REQ_SENT", "1차 요청", "", "", f"start:{start_page}", "", "", "", tiff_file, "QUEUED"
            )
            self._push_event(ACCENT_BLUE, "↗", f"발송 요청 ({callee})")
            self._redraw_kpis()
            self._redraw_channels()
            self._redraw_gauge()

    def _upsert_row(self, direction, fax_id, callee, tiff_name, status, attempt, recovered, ch, pages, remote_id, media_speed, duration, detail, tag):
        if fax_id in self.row_map:
            old = self.row_map[fax_id]["values"]
            if direction == "":
                direction = old[0]
            if callee == "":
                callee = old[2]
            if tiff_name == "":
                tiff_name = old[3]

        values = (direction, fax_id, callee, tiff_name, status, attempt, recovered, ch, pages, remote_id, media_speed, duration, detail)
        if fax_id in self.row_map:
            self.row_map[fax_id]["values"] = values
            self.row_map[fax_id]["tag"] = tag
            for tree, item_id in self.row_map[fax_id]["items"].items():
                tree.item(item_id, values=values, tags=(tag,))
        else:
            items = {}
            for tree in (self.tree_dash, self.tree_hist):
                items[tree] = tree.insert("", 0, values=values, tags=(tag,))
            self.row_map[fax_id] = {"values": values, "tag": tag, "items": items}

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
        self._log("RX", line)
        try:
            data = json.loads(line)
        except Exception as e:
            self._log("ERR", f"Invalid JSON: {e}")
            return

        msg_type = str(data.get("type", "")).upper()
        if msg_type == "PONG":
            self._push_event(ACCENT_CYAN, "P", "서버 응답 정상 (PONG)")
            return

        if msg_type == "ACK":
            fax_id = str(data.get("fax_id", ""))
            status = str(data.get("status", "UNKNOWN"))
            err_code = data.get("err_code", 0)
            err_msg = str(data.get("err_msg", ""))
            if status == "QUEUED":
                attempt_txt = "1차 대기"
                detail = "접수 완료"
                tag = "QUEUED"
                self._push_event(ACCENT_BLUE_L, "A", f"발송 큐 접수 ({fax_id[-6:]})")
            elif status == "RETRY_WAIT":
                attempt_txt = "재시도 대기"
                detail = err_msg
                tag = "PARTIAL"
                self.channel_states[1] = {"state": "Idle", "fax_id": "", "start_ts": None}
                self._push_event(ACCENT_AMBER, "R", f"재시도 대기 ({fax_id[-6:]})")
            else:
                attempt_txt = "거부"
                detail = f"[{err_code}] {err_msg}"
                tag = "REJECTED"
                if self.stats["queued"] > 0:
                    self.stats["queued"] -= 1
                self.stats["fail"] += 1
                self.channel_states[1] = {"state": "Error", "fax_id": fax_id, "start_ts": None}
                self._push_event(ACCENT_RED, "!", f"접수 거부 ({err_msg})")

            self._upsert_row("송신", fax_id, "", "", status, attempt_txt, "", "", "", "", "", "", detail, tag)
            self._redraw_kpis()
            self._redraw_channels()
            self._redraw_gauge()
            return

        if msg_type == "INBOUND":
            fax_id = str(data.get("fax_id", ""))
            result = str(data.get("result", "FAIL"))
            is_rec = int(data.get("recovered", 0))
            recovered = "Y" if is_rec else ""
            ch_num = int(data.get("channel", 0) or 0)
            ch = str(ch_num) if ch_num > 0 else "-"
            caller = str(data.get("caller_num", ""))
            callee = str(data.get("callee_num", ""))
            peer = f"{caller}→{callee}" if caller and callee else (caller or callee)
            rcvd_p = int(data.get("rcvd_pages", 0) or 0)
            pages = f"{rcvd_p}p"
            remote_id = str(data.get("remote_id", ""))
            tiff_file = str(data.get("tiff_file", ""))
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
            if tiff_file:
                detail_parts.append(tiff_file)
            if result != "SUCCESS":
                if err_msg:
                    detail_parts.append(f"[{err_code}] {err_msg}" if err_code else err_msg)
                if sip_cause:
                    detail_parts.append(f"SIP:{sip_cause}")
                if t30_hangup:
                    detail_parts.append(t30_hangup)
            detail = " | ".join(detail_parts)

            self.stats["total"] += 1
            self.stats["inbound"] += 1
            if is_rec:
                self.stats["recovered"] += 1

            if result == "SUCCESS":
                self.stats["success"] += 1
                attempt_txt = "수신 성공"
                ev_col, ev_b, tag, ch_st = ACCENT_CYAN, "↙", "INBOUND", "Success"
            elif result == "PARTIAL":
                self.stats["partial"] += 1
                attempt_txt = "부분 수신"
                ev_col, ev_b, tag, ch_st = ACCENT_AMBER, "↙", "PARTIAL", "Error"
            else:
                self.stats["fail"] += 1
                attempt_txt = "수신 실패"
                ev_col, ev_b, tag, ch_st = ACCENT_RED, "↙", "FAIL", "Error"

            if 1 <= ch_num <= 6:
                self.channel_states[ch_num] = {"state": ch_st, "fax_id": fax_id, "start_ts": None}

            prefix = "[복구] " if is_rec else ""
            self._push_event(ev_col, ev_b, f"{prefix}수신 {result} (CH{ch_num:02d}, {pages}, {caller or remote_id})")
            self._upsert_row(
                "수신", fax_id, peer, os.path.basename(tiff_file), result, attempt_txt, recovered, ch, pages, remote_id, media_speed, duration, detail, tag
            )
            self._redraw_kpis()
            self._redraw_channels()
            self._redraw_gauge()
            return

        if msg_type == "RES":
            fax_id = str(data.get("fax_id", ""))
            result = str(data.get("result", "FAIL"))
            attempt_n = int(data.get("attempt", 1) or 1)
            max_att = int(data.get("max_attempts", 1) or 1)
            if result == "SUCCESS":
                attempt_txt = f"{attempt_n}/{max_att} 성공"
            elif result == "PARTIAL":
                attempt_txt = f"{attempt_n}/{max_att} 부분성공"
            else:
                attempt_txt = f"{attempt_n}/{max_att} 실패"

            is_rec = int(data.get("recovered", 0))
            recovered = "Y" if is_rec else ""
            ch_num = int(data.get("channel", 0) or 0)
            ch = str(ch_num) if ch_num > 0 else "-"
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

            # Update stats
            if fax_id not in self.row_map:
                self.stats["total"] += 1
            elif self.stats["queued"] > 0:
                self.stats["queued"] -= 1

            if is_rec:
                self.stats["recovered"] += 1

            if result == "SUCCESS":
                self.stats["success"] += 1
                ev_col, ev_b = ACCENT_GREEN, "✓"
                ch_st = "Success"
            elif result == "PARTIAL":
                self.stats["partial"] += 1
                ev_col, ev_b = ACCENT_AMBER, "△"
                ch_st = "Error"
            else:
                self.stats["fail"] += 1
                ev_col, ev_b = ACCENT_RED, "✕"
                ch_st = "Error"

            if 1 <= ch_num <= 6:
                self.channel_states[ch_num] = {"state": ch_st, "fax_id": fax_id, "start_ts": None}

            prefix = "[복구] " if is_rec else ""
            if result == "SUCCESS":
                self._push_event(ev_col, ev_b, f"{prefix}성공 ({attempt_n}/{max_att}차, CH{ch_num:02d}, {pages}p)")
            else:
                short_reason = err_msg[:28] if err_msg else result
                self._push_event(ev_col, ev_b, f"{prefix}{result} ({attempt_n}/{max_att}차: {short_reason})")
            tiff_file = str(data.get("tiff_file", ""))
            tiff_name = os.path.basename(tiff_file) if tiff_file else ""
            self._upsert_row(
                "송신", fax_id, "", tiff_name, result, attempt_txt, recovered, ch, pages, remote_id, media_speed, duration, detail,
                result if result in ("SUCCESS", "PARTIAL", "FAIL") else "FAIL"
            )
            self._redraw_kpis()
            self._redraw_channels()
            self._redraw_gauge()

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
    SmartFaxManagerApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
