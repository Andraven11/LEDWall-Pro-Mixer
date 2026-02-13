#include "ui/theme.h"
#include <QString>

namespace ui {
namespace Theme {

QString globalStylesheet() {
    return QStringLiteral(R"QSS(

/* ═══════════════════════════════════════════════════════════════════
 *  Global
 * ═══════════════════════════════════════════════════════════════════ */

* {
    font-family: "Segoe UI", "Roboto", "Arial", sans-serif;
    font-size: 12px;
}

QMainWindow {
    background-color: #0d0d0d;
}

QWidget {
    background-color: #1a1a1a;
    color: #e0e0e0;
    border: none;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Menu bar
 * ═══════════════════════════════════════════════════════════════════ */

QMenuBar {
    background-color: #1a1a1a;
    color: #e0e0e0;
    border-bottom: 1px solid #303030;
    padding: 2px;
}

QMenuBar::item {
    padding: 4px 10px;
    border-radius: 3px;
}

QMenuBar::item:selected {
    background-color: #2196F3;
    color: white;
}

QMenu {
    background-color: #242424;
    color: #e0e0e0;
    border: 1px solid #3a3a3a;
    border-radius: 4px;
    padding: 4px 0;
}

QMenu::item {
    padding: 6px 28px;
}

QMenu::item:selected {
    background-color: #2196F3;
    color: white;
}

QMenu::separator {
    height: 1px;
    background-color: #3a3a3a;
    margin: 4px 8px;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Toolbar
 * ═══════════════════════════════════════════════════════════════════ */

QToolBar {
    background-color: #1a1a1a;
    border: none;
    border-bottom: 1px solid #303030;
    padding: 2px 4px;
    spacing: 4px;
}

QToolBar QToolButton {
    background-color: transparent;
    color: #e0e0e0;
    border: 1px solid transparent;
    border-radius: 4px;
    padding: 4px 10px;
    font-size: 12px;
}

QToolBar QToolButton:hover {
    background-color: #3a3a3a;
    border: 1px solid #4a4a4a;
}

QToolBar QToolButton:pressed {
    background-color: #2196F3;
}

QToolBar QToolButton:disabled {
    color: #444444;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Status bar
 * ═══════════════════════════════════════════════════════════════════ */

QStatusBar {
    background-color: #1a1a1a;
    color: #999999;
    border-top: 1px solid #303030;
    font-size: 11px;
}

QStatusBar QLabel {
    background-color: transparent;
    color: #999999;
    padding: 2px 8px;
    font-size: 11px;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Splitter
 * ═══════════════════════════════════════════════════════════════════ */

QSplitter::handle {
    background-color: #303030;
}

QSplitter::handle:horizontal {
    width: 2px;
}

QSplitter::handle:vertical {
    height: 2px;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Scroll area / bars
 * ═══════════════════════════════════════════════════════════════════ */

QScrollArea {
    background-color: #1a1a1a;
    border: none;
}

QScrollBar:horizontal {
    background-color: #1a1a1a;
    height: 8px;
    border: none;
}

QScrollBar::handle:horizontal {
    background-color: #4a4a4a;
    min-width: 30px;
    border-radius: 4px;
}

QScrollBar::handle:horizontal:hover {
    background-color: #5a5a5a;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: none;
    width: 0;
    height: 0;
}

QScrollBar:vertical {
    background-color: #1a1a1a;
    width: 8px;
    border: none;
}

QScrollBar::handle:vertical {
    background-color: #4a4a4a;
    min-height: 30px;
    border-radius: 4px;
}

QScrollBar::handle:vertical:hover {
    background-color: #5a5a5a;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: none;
    width: 0;
    height: 0;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Labels
 * ═══════════════════════════════════════════════════════════════════ */

QLabel {
    background-color: transparent;
    color: #e0e0e0;
}

QLabel#sectionTitle {
    font-size: 13px;
    font-weight: bold;
    color: #e0e0e0;
    padding: 4px 8px;
    background-color: transparent;
}

QLabel#monitorLabel {
    font-size: 11px;
    font-weight: bold;
    color: white;
    padding: 4px 8px;
    border-radius: 3px;
}

QLabel#previewLabel {
    background-color: #4CAF50;
    font-size: 11px;
    font-weight: bold;
    color: white;
    padding: 3px 12px;
    border-radius: 3px;
}

QLabel#programLabel {
    background-color: #f44336;
    font-size: 11px;
    font-weight: bold;
    color: white;
    padding: 3px 12px;
    border-radius: 3px;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Push buttons
 * ═══════════════════════════════════════════════════════════════════ */

QPushButton {
    background-color: #303030;
    color: #e0e0e0;
    border: 1px solid #4a4a4a;
    border-radius: 4px;
    padding: 6px 14px;
    font-size: 12px;
    min-height: 18px;
}

QPushButton:hover {
    background-color: #3a3a3a;
    border-color: #2196F3;
}

QPushButton:pressed {
    background-color: #2196F3;
    color: white;
}

QPushButton:disabled {
    background-color: #242424;
    color: #444444;
    border-color: #303030;
}

QPushButton#transitionButton {
    background-color: #303030;
    color: #e0e0e0;
    border: 1px solid #4a4a4a;
    border-radius: 4px;
    padding: 6px 10px;
    font-size: 11px;
    font-weight: bold;
    min-width: 60px;
}

QPushButton#transitionButton:hover {
    background-color: #3a3a3a;
    border-color: #2196F3;
}

QPushButton#transitionButton:pressed,
QPushButton#transitionButton:checked {
    background-color: #2196F3;
    color: white;
}

QPushButton#cutButton {
    background-color: #f44336;
    color: white;
    font-weight: bold;
    border: none;
    border-radius: 4px;
    padding: 8px 16px;
}

QPushButton#cutButton:hover {
    background-color: #e53935;
}

QPushButton#autoButton {
    background-color: #303030;
    color: #FFC107;
    font-weight: bold;
    border: 1px solid #FFC107;
    border-radius: 4px;
    padding: 8px 16px;
}

QPushButton#autoButton:hover {
    background-color: #FFC107;
    color: #1a1a1a;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Sliders
 * ═══════════════════════════════════════════════════════════════════ */

QSlider::groove:horizontal {
    height: 4px;
    background-color: #3a3a3a;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    background-color: #2196F3;
    width: 14px;
    height: 14px;
    margin: -5px 0;
    border-radius: 7px;
}

QSlider::handle:horizontal:hover {
    background-color: #42a5f5;
}

QSlider::groove:vertical {
    width: 4px;
    background-color: #3a3a3a;
    border-radius: 2px;
}

QSlider::handle:vertical {
    background-color: #e0e0e0;
    height: 12px;
    width: 22px;
    margin: 0 -9px;
    border-radius: 3px;
    border: 1px solid #666666;
}

QSlider::handle:vertical:hover {
    background-color: #ffffff;
}

QSlider::sub-page:vertical {
    background-color: #3a3a3a;
    border-radius: 2px;
}

QSlider::add-page:vertical {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #f44336, stop:0.15 #FFC107, stop:0.5 #4CAF50, stop:1.0 #4CAF50);
    border-radius: 2px;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Combo boxes
 * ═══════════════════════════════════════════════════════════════════ */

QComboBox {
    background-color: #303030;
    color: #e0e0e0;
    border: 1px solid #4a4a4a;
    border-radius: 4px;
    padding: 4px 8px;
    min-height: 20px;
}

QComboBox:hover {
    border-color: #2196F3;
}

QComboBox::drop-down {
    border: none;
    width: 20px;
}

QComboBox QAbstractItemView {
    background-color: #242424;
    color: #e0e0e0;
    border: 1px solid #3a3a3a;
    selection-background-color: #2196F3;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Table widget
 * ═══════════════════════════════════════════════════════════════════ */

QTableWidget {
    background-color: #1a1a1a;
    alternate-background-color: #212121;
    color: #e0e0e0;
    border: 1px solid #303030;
    border-radius: 4px;
    gridline-color: #303030;
    selection-background-color: #2196F3;
    selection-color: white;
}

QHeaderView::section {
    background-color: #242424;
    color: #999999;
    border: none;
    border-bottom: 1px solid #303030;
    border-right: 1px solid #303030;
    padding: 4px 8px;
    font-size: 11px;
    font-weight: bold;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Group boxes / frames for panels
 * ═══════════════════════════════════════════════════════════════════ */

QGroupBox {
    background-color: #242424;
    border: 1px solid #303030;
    border-radius: 6px;
    margin-top: 16px;
    padding-top: 16px;
    font-weight: bold;
    color: #e0e0e0;
}

QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    padding: 2px 10px;
    color: #2196F3;
    font-size: 12px;
}

QFrame#panelFrame {
    background-color: #242424;
    border: 1px solid #303030;
    border-radius: 6px;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Input thumbnail card
 * ═══════════════════════════════════════════════════════════════════ */

QFrame#inputCard {
    background-color: #242424;
    border: 2px solid #3a3a3a;
    border-radius: 4px;
    padding: 0px;
}

QFrame#inputCard:hover {
    border-color: #2196F3;
}

QFrame#inputCardSelected {
    background-color: #242424;
    border: 2px solid #4CAF50;
    border-radius: 4px;
    padding: 0px;
}

QFrame#inputCardProgram {
    background-color: #242424;
    border: 2px solid #f44336;
    border-radius: 4px;
    padding: 0px;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Spin boxes
 * ═══════════════════════════════════════════════════════════════════ */

QSpinBox, QDoubleSpinBox {
    background-color: #303030;
    color: #e0e0e0;
    border: 1px solid #4a4a4a;
    border-radius: 4px;
    padding: 2px 6px;
}

QSpinBox:focus, QDoubleSpinBox:focus {
    border-color: #2196F3;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Tab widget
 * ═══════════════════════════════════════════════════════════════════ */

QTabWidget::pane {
    background-color: #242424;
    border: 1px solid #303030;
    border-radius: 4px;
}

QTabBar::tab {
    background-color: #1a1a1a;
    color: #999999;
    border: none;
    border-bottom: 2px solid transparent;
    padding: 6px 16px;
    font-size: 11px;
}

QTabBar::tab:selected {
    color: #2196F3;
    border-bottom: 2px solid #2196F3;
}

QTabBar::tab:hover:!selected {
    color: #e0e0e0;
    border-bottom: 2px solid #666666;
}

/* ═══════════════════════════════════════════════════════════════════
 *  Tooltips
 * ═══════════════════════════════════════════════════════════════════ */

QToolTip {
    background-color: #303030;
    color: #e0e0e0;
    border: 1px solid #4a4a4a;
    border-radius: 3px;
    padding: 4px 8px;
    font-size: 11px;
}

)QSS");
}

} // namespace Theme
} // namespace ui
