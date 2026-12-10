#!/usr/bin/env python3
"""Janelas que aparecem por cima do jogo (chamadas pelo servidor local com o jogo pausado).

  agdx popup card   -> escolher / criar / apagar Banapass. Saída (stdout): código de acesso escolhido,
                          ou nada (jogar sem cartão)
  agdx popup pause  -> pausa: "continuar" ou "sair". Saída: continue | quit
"""
import json, os, sys, time

if os.name != "nt":
    os.environ.setdefault("QT_QPA_PLATFORM", "xcb")  # no X (XWayland) o "sempre no topo" funciona por cima do jogo
from . import config as cfgmod                        # reaproveita os cartões e o tema do configurador
from PySide6.QtCore import Qt, QTimer
from PySide6.QtGui import QFont
from PySide6.QtWidgets import (QApplication, QDialog, QHBoxLayout, QInputDialog, QLabel, QListWidget,
                               QListWidgetItem, QMessageBox, QPushButton, QVBoxLayout)

BIG = "QPushButton{font-size:18px;padding:12px 18px;border-radius:8px;} QPushButton:focus{border:3px solid #ffd34d;}"


class Popup(QDialog):
    def __init__(self, title):
        super().__init__()
        self.setWindowTitle(title)
        self.setWindowFlags(Qt.Dialog | Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint)
        self.setStyleSheet("QDialog{border:3px solid #e62828;border-radius:12px;}" + BIG +
                           "QListWidget{font-size:18px;} QListWidget::item{padding:8px;}")
        self.result_text = ""

    def showEvent(self, e):
        super().showEvent(e)
        QTimer.singleShot(50, self.grab_focus)
        QTimer.singleShot(400, self.grab_focus)

    def grab_focus(self):
        self.raise_(); self.activateWindow()


class CardPicker(Popup):
    def __init__(self):
        super().__init__("Banapass")
        lay = QVBoxLayout(self)
        t = QLabel("💳 <b>Qual Banapass você quer usar?</b>")
        t.setStyleSheet("font-size:24px;"); lay.addWidget(t)
        lay.addWidget(QLabel("O jogo fica pausado enquanto você escolhe.  ↑↓ escolhe · Enter usa · Esc joga sem cartão"))
        self.list = QListWidget(); self.list.itemActivated.connect(lambda *_: self.use())
        lay.addWidget(self.list, 1)
        row = QHBoxLayout()
        self.b_use = QPushButton("✔ Usar este cartão"); self.b_use.clicked.connect(self.use)
        self.b_use.setStyleSheet("QPushButton{background:#1f6fd1;color:white;font-weight:700;}")
        b_new = QPushButton("＋ Criar cartão novo"); b_new.clicked.connect(self.create)
        b_del = QPushButton("🗑 Apagar"); b_del.clicked.connect(self.delete)
        b_none = QPushButton("Jogar sem cartão"); b_none.clicked.connect(self.reject)
        for b in (self.b_use, b_new, b_del, b_none): row.addWidget(b)
        lay.addLayout(row)
        self.resize(820, 560)
        self.reload()

    def reload(self, keep=None):
        self.cards = cfgmod.load_cards()
        active = ""
        try:
            import configparser
            c = configparser.ConfigParser(interpolation=None, strict=False); c.optionxform = str
            c.read(cfgmod.INI, encoding="utf-8"); active = c.get("Card", "AccessCode", fallback="")
        except Exception:
            pass
        self.list.clear(); sel = 0
        for i, c in enumerate(self.cards):
            pl = c.get("player_name") or "jogador novo"
            prog = " · progresso salvo" if c.get("data", {}).get("player_save") else ""
            it = QListWidgetItem(f"{'★ ' if c['access_code'] == active else ''}{c.get('name', 'Cartão')}  —  {pl}{prog}")
            self.list.addItem(it)
            if c["access_code"] == (keep or active): sel = i
        if self.cards: self.list.setCurrentRow(sel)
        self.list.setFocus()

    def sel(self):
        r = self.list.currentRow()
        return self.cards[r] if 0 <= r < len(self.cards) else None

    def use(self):
        c = self.sel()
        if c:
            self.result_text = c["access_code"]; self.accept()

    def create(self):
        name, ok = QInputDialog.getText(self, "Novo cartão", "Nome do cartão:", text=f"Cartão {len(self.cards) + 1}")
        if not ok: return
        c = {"name": name.strip() or "Cartão", "access_code": cfgmod.new_access_code({x["access_code"] for x in self.cards}),
             "chip_id": cfgmod.new_chip_id(), "created": int(time.time())}
        cfgmod.write_card(c); self.reload(keep=c["access_code"])

    def delete(self):
        c = self.sel()
        if not c: return
        if QMessageBox.question(self, "Apagar cartão", f"Apagar o cartão “{c.get('name')}” e o progresso dele?\n"
                                "(vai para cards/lixeira)") != QMessageBox.Yes:
            return
        import shutil
        trash = os.path.join(cfgmod.CARDS, "lixeira"); os.makedirs(trash, exist_ok=True)
        shutil.move(c["_file"], os.path.join(trash, f"{int(time.time())}-{os.path.basename(c['_file'])}"))
        self.reload()


class PauseBox(Popup):
    def __init__(self):
        super().__init__("Pausa")
        lay = QVBoxLayout(self)
        t = QLabel("⏸  <b>Jogo pausado</b>"); t.setStyleSheet("font-size:28px;"); t.setAlignment(Qt.AlignCenter)
        lay.addWidget(t)
        info = QLabel("Sair salva o progresso do Banapass antes de fechar o jogo.\n"
                      "(uma corrida pela metade não conta: o jogo grava o progresso ao terminar cada corrida)")
        info.setAlignment(Qt.AlignCenter); info.setWordWrap(True); lay.addWidget(info)
        row = QHBoxLayout()
        b_go = QPushButton("▶  Continuar jogando"); b_go.clicked.connect(self.reject)
        b_go.setStyleSheet("QPushButton{background:#1f6fd1;color:white;font-weight:700;}")
        b_quit = QPushButton("⏏  Salvar e sair"); b_quit.clicked.connect(self.quit)
        b_quit.setStyleSheet("QPushButton{background:#e62828;color:white;font-weight:700;}")
        row.addWidget(b_go); row.addWidget(b_quit); lay.addLayout(row)
        b_go.setDefault(True); b_go.setFocus()
        self.resize(620, 260)

    def quit(self):
        self.result_text = "quit"; self.accept()


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    mode = argv[0] if argv else "pause"
    app = QApplication([])
    cfgmod.apply_theme(app)
    f = app.font(); f.setPointSize(f.pointSize() + 2); app.setFont(f)
    w = CardPicker() if mode == "card" else PauseBox()
    scr = app.primaryScreen().geometry()
    w.move(scr.center() - w.rect().center())
    w.exec()
    out = w.result_text or ("continue" if mode == "pause" else "")
    print(out, flush=True)
