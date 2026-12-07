"""Qt discovery/pairing wizard. Network work runs off the GUI thread."""
import asyncio
from pathlib import Path
from PySide6.QtCore import QThread, Signal, Qt
from PySide6.QtWidgets import (QDialog, QVBoxLayout, QHBoxLayout, QLabel, QListWidget,
    QListWidgetItem, QPushButton, QLineEdit, QComboBox, QFormLayout)
from gateway_discovery import discover
from gateway_connection import setup_directory, trusted_gateway, pair_gateway


class Work(QThread):
    progress = Signal(str, object)
    def __init__(self, action, parent):
        super().__init__(parent); self.action=action; self.loop=None; self.task=None
    def run(self):
        async def execute():
            self.loop=asyncio.get_running_loop();self.task=asyncio.current_task()
            if self.isInterruptionRequested(): return
            try: self.progress.emit('result', await self.action(self.progress.emit))
            except asyncio.CancelledError: self.progress.emit('cancelled', None)
            except Exception as error:
                # Third-party transport errors can contain URLs/protocol material.
                message=str(error) if isinstance(error, ValueError) else 'Connection unavailable. Check the Pi, Tailscale and verified SSH setup, then retry.'
                self.progress.emit('error', message)
        asyncio.run(execute())
    def cancel(self):
        self.requestInterruption()
        if self.loop and self.task:
            try:self.loop.call_soon_threadsafe(self.task.cancel)
            except RuntimeError:pass


class GatewayDialog(QDialog):
    def __init__(self, parent=None, *, config=None, scanner=discover, verifier=trusted_gateway, pairer=pair_gateway):
        super().__init__(parent)
        self.config=Path(config) if config else setup_directory()/'ssh.conf'
        self.scanner,self.verifier,self.pairer=scanner,verifier,pairer
        self.work=None;self.mode=None;self.closing=False
        self.setWindowTitle('Find and pair an Amiga');self.resize(710,500)
        layout=QVBoxLayout(self);layout.setSpacing(12)
        intro=QLabel('Find a Termic gateway nearby, or use the saved Pi connection.\nPairing uses the verified SSH connection; the Amiga approves access.')
        intro.setWordWrap(True);layout.addWidget(intro)
        self.list=QListWidget();self.list.setMaximumHeight(170);self.list.setObjectName('gateway-list');layout.addWidget(self.list)
        self.list.currentItemChanged.connect(self.selected)
        self.details=QLabel('Choose Find gateways to search.');self.details.setWordWrap(True);self.details.setTextFormat(Qt.PlainText);layout.addWidget(self.details)
        form=QFormLayout();form.setFieldGrowthPolicy(QFormLayout.AllNonFixedFieldsGrow);layout.addLayout(form)
        self.name=QLineEdit('Termic computer');self.name.setMaxLength(80);self.name.setObjectName('computer-name');form.addRow('Computer name',self.name)
        self.permissions=QComboBox();self.permissions.addItems(['Read only','Read and control']);self.permissions.setObjectName('permissions');form.addRow('Request access',self.permissions)
        self.permissions.setToolTip('Read only allows inspection. Read and control allows file changes, builds and commands, if approved on the Amiga.')
        self.code=QLabel('');self.code.setObjectName('pair-code');self.code.setAlignment(Qt.AlignCenter);self.code.setStyleSheet('font-size: 28px; font-weight: 600;');layout.addWidget(self.code)
        self.status=QLabel('');self.status.setWordWrap(True);self.status.setTextFormat(Qt.PlainText);self.status.setObjectName('pair-status');layout.addWidget(self.status)
        row=QHBoxLayout();layout.addLayout(row)
        self.find=QPushButton('Find gateways');self.find.setObjectName('find-gateways');self.find.clicked.connect(self.scan);row.addWidget(self.find)
        self.pair=QPushButton('Pair selected Amiga');self.pair.setObjectName('pair-gateway');self.pair.setEnabled(False);self.pair.clicked.connect(self.begin_pair);row.addWidget(self.pair)
        self.cancel=QPushButton('Cancel pairing');self.cancel.setEnabled(False);self.cancel.clicked.connect(self.cancel_work);row.addWidget(self.cancel)
        self.close_button=QPushButton('Close');self.close_button.clicked.connect(self.close);row.addWidget(self.close_button)
    def selected(self):
        row=self.list.currentItem().data(Qt.UserRole) if self.list.currentItem() else None
        self.pair.setEnabled(bool(row) and self.work is None)
        if row:
            self.details.setText(row['name']+' | '+row['source']+' | Tailscale: '+row['tail']+'\n'+('LAN: '+', '.join(row['addresses']) if row['addresses'] else 'Available through the saved connection.'))
    def start_work(self, mode, action):
        if self.work:return
        self.mode=mode;self.work=Work(action,self);worker=self.work
        worker.progress.connect(self.handle_progress);worker.finished.connect(self.worker_finished)
        self.find.setEnabled(False);self.pair.setEnabled(False);self.name.setEnabled(False);self.permissions.setEnabled(False);self.list.setEnabled(False);self.cancel.setEnabled(True)
        worker.start()
    def scan(self):
        self.code.clear();self.list.clear();self.status.setText('Searching the local network and checking the saved Pi connection...')
        async def action(emit):
            rows=[];warning=''
            async def local():
                try:return await self.scanner()
                except Exception:return []
            scan=asyncio.create_task(local())
            try:
                try:rows.append(await self.verifier(self.config))
                except Exception:warning='Saved connection unavailable. First-time setup requires a verified Pi SSH key.'
                found=await scan
                # Same identity still appears only once; conflicting routes remain visible.
                for row in found:
                    duplicate=next((r for r in rows if r['id']==row['id'] and r['tail']==row['tail']),None)
                    if duplicate:duplicate.update(source='LAN and saved connection', addresses=row['addresses'])
                    else:rows.append(row)
                return {'rows':rows,'warning':warning}
            finally:
                scan.cancel();await asyncio.gather(scan,return_exceptions=True)
        self.start_work('scan',action)
    def begin_pair(self):
        item=self.list.currentItem()
        if not item:return
        row=dict(item.data(Qt.UserRole));name=self.name.text().strip()
        scopes='amiga:read' if self.permissions.currentIndex()==0 else 'amiga:read amiga:control'
        self.code.clear();self.status.setText('Verifying the selected Amiga before requesting access...')
        async def action(emit):
            return await self.pairer(row,self.config,name,scopes,
                notify=lambda text:emit('message',text),on_code=lambda code:emit('code',code))
        self.start_work('pair',action)
    def handle_progress(self, kind, value):
        if kind=='code':
            self.code.setText(value)
        elif kind in ('message','error'):self.status.setText(value)
        elif kind=='cancelled':self.status.setText('Cancelled. Any pending request expires after five minutes; it can also be declined on the Amiga.')
        elif kind=='result':
            if self.mode=='scan':
                for row in value['rows']:
                    item=QListWidgetItem(row['name']+'  ('+row['source']+')');item.setData(Qt.UserRole,row);self.list.addItem(item)
                if self.list.count():self.list.setCurrentRow(0)
                self.status.setText(value['warning'] or ('Select an Amiga and request access.' if self.list.count() else 'No gateway found. Check the Pi and local network, then retry.'))
            else:
                self.code.clear();self.status.setText('Paired. The Amiga controls the granted permissions. Start the proxy to use this connection.')
    def worker_finished(self):
        worker=self.work;self.work=None
        if worker:worker.deleteLater()
        self.find.setEnabled(True);self.name.setEnabled(True);self.permissions.setEnabled(True);self.list.setEnabled(True);self.cancel.setEnabled(False);self.selected()
        if self.closing:self.close()
    def cancel_work(self):
        if self.work:self.work.cancel()
    def closeEvent(self,event):
        if self.work:
            self.closing=True;self.cancel_work();event.ignore()
        else:event.accept()
