/*
 * pleroma_canvas.cpp -- Fractal QImage viewport.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 */

#include "pleroma_canvas.h"

#include "pleroma_export.h"

#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmap>
#include <QWheelEvent>
#include <cmath>

PleromaCanvas::PleromaCanvas(QWidget *parent)
    : QWidget(parent)
{
    setAutoFillBackground(false);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
}

void PleromaCanvas::setImage(const QImage &img) {
    m_dragOffset = {};
    m_img = img;
    update();
}

void PleromaCanvas::setViewport(double xMin, double xMax, double yMin, double yMax) {
    m_dragOffset = {};
    m_xMin = xMin; m_xMax = xMax;
    m_yMin = yMin; m_yMax = yMax;
}

void PleromaCanvas::getViewport(double &xMin, double &xMax, double &yMin, double &yMax) const {
    xMin = m_xMin; xMax = m_xMax;
    yMin = m_yMin; yMax = m_yMax;
}

void PleromaCanvas::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (!m_dragging) emit viewportChanged(m_xMin, m_xMax, m_yMin, m_yMax);
}

void PleromaCanvas::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), m_bg);
    if (m_img.isNull()) return;
    /* Scale to fit preserving aspect */
    const QSize fitted = m_img.size().scaled(size(), Qt::KeepAspectRatio);
    const QPoint origin((width() - fitted.width()) / 2, (height() - fitted.height()) / 2);
    p.setRenderHint(QPainter::SmoothPixmapTransform, !m_dragging);
    p.drawImage(QRect(origin + m_dragOffset.toPoint(), fitted), m_img);
}

void PleromaCanvas::mousePressEvent(QMouseEvent *ev) {
    if (ev->button() == Qt::LeftButton) {
        m_dragging = true;
        m_priorOffset = m_dragOffset;
        emit dragStarted();
        m_dragStartPx = ev->position();
        m_dragStartXmin = m_xMin; m_dragStartXmax = m_xMax;
        m_dragStartYmin = m_yMin; m_dragStartYmax = m_yMax;
        setCursor(Qt::ClosedHandCursor);
    }
}

void PleromaCanvas::mouseMoveEvent(QMouseEvent *ev) {
    if (!m_dragging) return;
    if (width() <= 0 || height() <= 0) return;
    const QPointF delta = ev->position() - m_dragStartPx;
    m_dragOffset = m_priorOffset + delta;
    const double dx = delta.x() * (m_dragStartXmax - m_dragStartXmin) / width();
    const double dy = delta.y() * (m_dragStartYmax - m_dragStartYmin) / height();
    m_xMin = m_dragStartXmin - dx;
    m_xMax = m_dragStartXmax - dx;
    m_yMin = m_dragStartYmin - dy;
    m_yMax = m_dragStartYmax - dy;
    update();
    /* Emit on release, not during drag, so we don't spam re-computes. */
}

void PleromaCanvas::mouseReleaseEvent(QMouseEvent *ev) {
    if (ev->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        setCursor(Qt::CrossCursor);
        emit viewportChanged(m_xMin, m_xMax, m_yMin, m_yMax);
    }
}

void PleromaCanvas::wheelEvent(QWheelEvent *ev) {
    if (width() <= 0 || height() <= 0) return;
    /* Zoom factor: each notch = 1/1.2 or 1.2 */
    const double factor = (ev->angleDelta().y() > 0) ? 1.0 / 1.2 : 1.2;
    /* Zoom centered at cursor */
    const QPointF pos = ev->position();
    const double cx = m_xMin + (m_xMax - m_xMin) * pos.x() / width();
    const double cy = m_yMin + (m_yMax - m_yMin) * pos.y() / height();
    m_xMin = cx + (m_xMin - cx) * factor;
    m_xMax = cx + (m_xMax - cx) * factor;
    m_yMin = cy + (m_yMin - cy) * factor;
    m_yMax = cy + (m_yMax - cy) * factor;
    emit viewportChanged(m_xMin, m_xMax, m_yMin, m_yMax);
}

bool PleromaCanvas::exportPng(const QString &path, QString *error) const {
    return pleroma::exportPngAtomically(m_img, path, error);
}
