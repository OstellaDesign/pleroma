#pragma once
/*
 * pleroma_canvas.h -- Fractal QImage viewport with pan/zoom.
 *
 * Middle-mouse or left-drag pans. Scroll wheel zooms toward cursor.
 * Emits viewportChanged(xMin, xMax, yMin, yMax) so the studio can
 * re-compute at the new bounds.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 */

#include <QImage>
#include <QWidget>

class PleromaCanvas : public QWidget {
    Q_OBJECT
public:
    explicit PleromaCanvas(QWidget *parent = nullptr);

    void setImage(const QImage &img);
    void setViewport(double xMin, double xMax, double yMin, double yMax);
    void getViewport(double &xMin, double &xMax, double &yMin, double &yMax) const;

    void setBackgroundColor(const QColor &c) { m_bg = c; update(); }

    bool exportPng(const QString &path, QString *error = nullptr) const;
    bool hasImage() const noexcept { return !m_img.isNull(); }

signals:
    void dragStarted();
    void viewportChanged(double xMin, double xMax, double yMin, double yMax);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *ev) override;
    void mousePressEvent(QMouseEvent *ev) override;
    void mouseMoveEvent(QMouseEvent *ev) override;
    void mouseReleaseEvent(QMouseEvent *ev) override;
    void wheelEvent(QWheelEvent *ev) override;

private:
    QImage  m_img;
    QColor  m_bg{0x05, 0x04, 0x04};

    double  m_xMin = -2.5, m_xMax = 1.0;
    double  m_yMin = -1.25, m_yMax = 1.25;

    bool    m_dragging    = false;
    QPointF m_dragStartPx, m_dragOffset, m_priorOffset;
    double  m_dragStartXmin = 0, m_dragStartXmax = 0;
    double  m_dragStartYmin = 0, m_dragStartYmax = 0;
};
