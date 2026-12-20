/*
 * SOLUTOR STUDIO -- Main application window for Pleroma.
 * Frameless ARMISTICE chrome: oak-grain title bar, ALCHYMISTA -- er,
 * SOLUTOR -- identity sidebar with preset dropdown, parameter sliders,
 * hue shift + iteration controls, live fractal canvas with pan/zoom.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 * AUTHOR: Star Seeker
 */

#pragma once

#include <QMainWindow>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTimer>

#include <memory>

#include "armistice/armistice_chrome.h"
#include "armistice/armistice_toast.h"   // Toast (save/export feedback)
#include "armistice/armistice_widgets.h"
#include "pleroma_canvas.h"
#include "pleroma_render_worker.h"
#include "pleroma_types.h"

class QCloseEvent;

class SolutorStudio : public QMainWindow {
    Q_OBJECT
public:
    explicit SolutorStudio(QWidget *parent = nullptr);
    ~SolutorStudio() override;

    void keyPressEvent(QKeyEvent *event) override;

protected:
    void closeEvent(QCloseEvent *event) override;

#ifdef _WIN32
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
#endif

private slots:
    void onPresetChanged(const QString &text);
    void onParam1Changed(int value);
    void onParam2Changed(int value);
    void onHueChanged(int value);
    void onIterChanged(int value);
    void onViewportChanged(double xMin, double xMax, double yMin, double yMax);
    void resetViewport();
    void recompute();
    void onRenderReady(pleroma::RenderResult result);
    void savePreset();
    void exportPng();

private:
    static constexpr const char *IDENTITY_LAT = "SOLUTOR";

    void buildSidebar(QVBoxLayout *lay, const QColor &identityC1);
    void applySpeedStyles();
    void updateParamLabels();
    void updateMetaPanel();
    void scheduleRecompute();
    void stopRenderWorker();

    /* Chrome */
    ArmisticeTitleBar *m_titleBar = nullptr;

    /* Sidebar controls */
    Armistice::ArmisticeDropdown *m_presetDropdown = nullptr;
    QLabel *m_param1Label = nullptr;
    QLabel *m_param2Label = nullptr;
    QSlider *m_param1Slider = nullptr;
    QSlider *m_param2Slider = nullptr;
    QLabel *m_param1Value = nullptr;
    QLabel *m_param2Value = nullptr;
    QSlider *m_hueSlider  = nullptr;
    QSlider *m_iterSlider = nullptr;
    QLabel  *m_hueValue   = nullptr;
    QLabel  *m_iterValue  = nullptr;
    QLabel  *m_metaLabel  = nullptr;
    QPushButton *m_btnRecompute = nullptr;
    QPushButton *m_btnReset     = nullptr;
    QPushButton *m_btnSave      = nullptr;
    QPushButton *m_btnExport    = nullptr;
    Toast       *m_toast        = nullptr;   // QA-swarm fix: save/export I/O feedback

    /* Core */
    PleromaCanvas *m_canvas = nullptr;
    pleroma::FractalType m_type = pleroma::FractalType::MANDELBROT;
    double m_p1 = 0.0, m_p2 = 0.0;
    double m_hueShift = 0.0;
    int    m_maxIter  = 256;

    QTimer m_recomputeTimer;
    std::unique_ptr<pleroma::RenderWorker> m_renderWorker;
    bool m_renderBusy = false;
    quint64 m_requestedEpoch = 0;
    quint64 m_displayedEpoch = 0;
    bool m_closing = false;

    int    m_escCount    = 0;
    qint64 m_lastEscTime = 0;
};
