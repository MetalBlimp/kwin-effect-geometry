from PySide6.QtCore import Qt
from PySide6.QtGui import QColor, QFont, QPainter, QPen
from PySide6.QtWidgets import QApplication, QWidget

class Pattern(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("CRT Shader Visual Test")
        self.setAttribute(Qt.WidgetAttribute.WA_OpaquePaintEvent)

    def paintEvent(self, event):
        p = QPainter(self)
        w, h = self.width(), self.height()
        p.fillRect(self.rect(), QColor("#101820"))

        # Eight color bars.
        bars = ["#ffffff", "#ffff00", "#00ffff", "#00ff00",
                "#ff00ff", "#ff0000", "#0000ff", "#000000"]
        bar_h = int(h * 0.22)
        for i, color in enumerate(bars):
            x0 = i * w // len(bars)
            x1 = (i + 1) * w // len(bars)
            p.fillRect(x0, 0, x1 - x0, bar_h, QColor(color))

        # Fine alignment grid.
        p.setPen(QPen(QColor(100, 150, 180, 100), 1))
        for x in range(0, w, 40):
            p.drawLine(x, bar_h, x, h)
        for y in range(bar_h, h, 40):
            p.drawLine(0, y, w, y)

        # Center cross and concentric circles.
        cx, cy = w // 2, (h + bar_h) // 2
        p.setPen(QPen(QColor("#ffffff"), 2))
        p.drawLine(cx, bar_h, cx, h)
        p.drawLine(0, cy, w, cy)
        for r in (60, 120, 180, 240):
            p.drawEllipse(cx-r, cy-r, 2*r, 2*r)

        # Edge markers and labels.
        p.setFont(QFont("Monospace", 18, QFont.Weight.Bold))
        p.drawText(20, bar_h + 35, "TOP LEFT")
        p.drawText(w - 180, bar_h + 35, "TOP RIGHT")
        p.drawText(20, h - 20, "BOTTOM LEFT")
        p.drawText(w - 210, h - 20, "BOTTOM RIGHT")
        p.drawText(cx - 100, cy - 15, "CENTER")

        # Edge-aligned calibration border, entirely inside the source.
        # Solid magenta outer band with a black inner outline.
        thickness = 6
        inner = 2

        magenta = QColor("#ff8800")
        black = QColor("#000000")

        # Outer band
        p.fillRect(0, 0, w, thickness, magenta)
        p.fillRect(0, h - thickness, w, thickness, magenta)
        p.fillRect(0, 0, thickness, h, magenta)
        p.fillRect(w - thickness, 0, thickness, h, magenta)

        # Inner contrast outline
        p.fillRect(thickness, thickness,
                   w - 2 * thickness, inner, black)
        p.fillRect(thickness, h - thickness - inner,
                   w - 2 * thickness, inner, black)
        p.fillRect(thickness, thickness,
                   inner, h - 2 * thickness, black)
        p.fillRect(w - thickness - inner, thickness,
                   inner, h - 2 * thickness, black)

        p.end()

app = QApplication([])
window = Pattern()
window.showFullScreen()
app.exec()
