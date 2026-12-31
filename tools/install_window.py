"""Tk front end for install_guide. SDK work runs outside the Tk event loop."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import tkinter as tk
from tkinter import filedialog, messagebox, ttk


class GuideWindow:
    def __init__(self, window, api, worker, state):
        self.window, self.api, self.worker, self.state = window, api, worker, state
        self.target = self.data = None
        self.busy = False
        self.info = tk.StringVar(value="只装单机版。首次准备需要联网，已有固件也可直接选文件。")
        self.backed_up = tk.BooleanVar()
        frame = ttk.Frame(window, padding=22)
        frame.pack(fill="both", expand=True)
        frame.columnconfigure(0, weight=1)
        frame.columnconfigure(1, weight=1)
        ttk.Label(frame, text="BabyBox   /   单机版 2.0.0", font=("TkDefaultFont", 18, "bold")).grid(
            row=0, column=0, columnspan=2, sticky="w", pady=(0,12))
        self.download = self.button(frame, 1, "下载并校验官方固件", self.get_package, 0)
        self.local = self.button(frame, 1, "选择已有 .irisfw 文件", self.choose_file, 1)
        self.scan = self.button(frame, 2, "准备固定版 SDK，检查单台 USB 设备", self.inspect)
        ttk.Label(frame, text="仅连接一台 ESP-Mosaico。先进入 Vibe Mode，再检查。").grid(
            row=3,column=0,columnspan=2,sticky="w")
        self.check = ttk.Checkbutton(frame, variable=self.backed_up, command=self.controls,
            text="已在别处备份个人资料并留存旧安装包。我理解将替换现有应用。")
        self.check.grid(row=4, column=0, columnspan=2, sticky="w", pady=12)
        self.submit = self.button(frame, 5, "核对设备并安装一次…", self.confirm)
        ttk.Separator(frame).grid(row=6, column=0, columnspan=2, sticky="ew", pady=12)
        ttk.Label(frame, text="原操作编号（中断后只核对，不重写）").grid(row=7, column=0, columnspan=2, sticky="w")
        self.number = ttk.Entry(frame, width=43)
        self.number.grid(row=8, column=0, sticky="ew", pady=6)
        self.query = self.button(frame, 8, "查询原操作", self.lookup, 1)
        ttk.Label(frame, textvariable=self.info, wraplength=490, justify="left",
                  foreground="#365483").grid(row=9, column=0, columnspan=2, sticky="w", pady=10)
        self.refresh(initial=True)
        window.protocol("WM_DELETE_WINDOW", self.close)

    @staticmethod
    def button(frame, row, text, action, col=None):
        button = ttk.Button(frame, text=text, command=action)
        button.grid(row=row, column=col or 0, columnspan=2 if col is None else 1,
                    sticky="ew", padx=2, pady=5, ipady=4)
        return button

    def controls(self):
        locked = (self.state/"pending.json").exists()
        general = not self.busy and not locked
        for button, active in ((self.download,general), (self.local,general),
                (self.scan,general and self.data), (self.check,general and self.target),
                (self.submit,general and self.target and self.backed_up.get()),
                (self.query,locked and not self.busy)):
            button.configure(state="normal" if active else "disabled")

    def refresh(self, initial=False):
        if (self.state/"pending.json").exists():
            if initial:
                self.info.set(self.api.UNKNOWN)
            try:
                number = self.api.Installer(self.state, None).operation_id()
                if number:
                    self.number.delete(0,"end")
                    self.number.insert(0, number)
            except (OSError, ValueError):
                self.info.set("安装记录不完整。请保留记录，在原 SDK 目录检查日志，勿重新写入。")
        self.controls()

    def run(self, message, action, done):
        if self.busy:
            return
        self.busy = True
        self.controls()
        self.info.set(message)
        task = self.worker.submit(action)

        def poll():
            if not task.done():
                self.window.after(120, poll)
                return
            self.busy = False
            try:
                done(task.result())
            except ValueError as error:
                self.info.set(str(error) if type(error) is ValueError else "记录格式异常。请核对原 SDK 和本机记录。")
            except Exception:
                self.info.set("操作未完成。请检查 Git、Python、网络与本机目录权限。")
            finally:
                self.refresh()
        poll()

    def choose_file(self):
        path = filedialog.askopenfilename(filetypes=[("BabyBox 2.0.0","*.irisfw")])
        if path:
            self.get_package(Path(path))

    def get_package(self, path=None):
        self.data = self.target = None
        self.backed_up.set(False)
        def checked(data):
            self.data = data
            self.info.set("官方固件 SHA-256 一致。准备好备份后，进入 Vibe Mode，用 USB 数据线接上盒子。")
        self.run("正在核验固件…", lambda: self.api.package(path), checked)

    def session(self):
        return self.api.Installer(self.state, self.api.prepare_sdk(self.state))

    def inspect(self):
        self.target = None
        self.backed_up.set(False)
        def read():
            return self.session().scan()
        def ready(result):
            self.target = result
            self.info.set(f"已核对 ESP32-S31 和分区。设备 {self.target.identity}\n"
                          f"{self.target.endpoint}   ·   Vibe Mode {self.target.version}\n请核对设备并确认备份。")
        self.run("准备 SDK 并读取状态。首次下载可能需要几分钟…", read, ready)

    def confirm(self):
        target, backup = self.target, self.backed_up.get()
        if self.busy or target is None or not backup:
            return
        if not messagebox.askyesno("写入前最后确认", f"设备 {target.identity}\n{target.endpoint}\n\n"
                "将替换当前应用、分区表和配套资源。不能自动退回。\n请保持供电和 USB 连接。现在写入一次？",
                default=messagebox.NO, icon=messagebox.WARNING):
            return
        self.target = None
        self.backed_up.set(False)
        self.run("正在重查状态并安装。请勿断电、拔线或关闭窗口。",
                 lambda: self.session().install(target, self.data, backup, target.identity), self.info.set)

    def lookup(self):
        number = self.number.get().strip()
        self.run("只查询原操作和实时设备状态…", lambda: self.session().recheck(number), self.info.set)

    def close(self):
        if self.busy:
            messagebox.showinfo("操作仍在进行", "请保持 USB 连接，等待窗口给出结果。")
            return
        self.window.destroy()


def launch(api):
    window = tk.Tk()
    window.title("BabyBox · USB 安装向导")
    with ThreadPoolExecutor(max_workers=1) as worker:
        GuideWindow(window, api, worker, Path.home()/".babybox-install")
        window.mainloop()
