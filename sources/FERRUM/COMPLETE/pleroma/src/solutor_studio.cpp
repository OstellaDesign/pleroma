/*
 * SOLUTOR STUDIO -- Full ARMISTICE chrome implementation.
 *
 * Sidebar: sigil -> identity header -> FRACTAL preset dropdown ->
 *          two parameter sliders (labels swap per preset) ->
 *          HUE + ITER sliders -> metadata panel -> buttons
 * Canvas: QImage fractal viewport with pan/zoom.
 *
 * Compute pipeline: preset/param/viewport change -> immutable snapshot ->
 * latest-only worker render -> GUI-thread publication. Superseded work is
 * cooperatively cancelled inside the fractal and colormap loops.
 *
 * ARMISTICE Protocol // SOLUTOR // THE SOLVER
 */

#include "solutor_studio.h"
#include <QMessageBox>
#include "armistice/armistice_paths.h"

#include "pleroma_export.h"
#include "pleroma_preset_store.h"

#include "armistice/armistice_anim.h"
#include "armistice/armistice_bootstrap.h"
#include "armistice/armistice_chrome.h"
#include "armistice/armistice_theme.h"
#include "armistice/armistice_toast.h"
#include "armistice/armistice_widgets.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QStyleOptionSlider>
#include <QThread>
#include <QVBoxLayout>

#ifdef _WIN32
#include <windows.h>
#endif

using Armistice::Palette;
using Armistice::toHex;
using Armistice::ArmisticeIdentityHeader;
using Armistice::ArmisticeSectionLabel;
using Armistice::ArmisticeSigil;
using Armistice::ArmisticeDropdown;

/* Slider mapping: sliders are integer 0..1000, parameters are double
   [-2, 2] centered at 500. Scale factor: 1 unit slider = 0.004 param. */
static constexpr double SLIDER_RANGE = 2.0;
static inline int     toSlider(double v) { return static_cast<int>((v / SLIDER_RANGE + 1.0) * 500.0 + 0.5); }
static inline double  fromSlider(int  v) { return (static_cast<double>(v) / 500.0 - 1.0) * SLIDER_RANGE; }

namespace {

class PleromaSlider final : public QSlider {
public:
    enum class Origin { Minimum, Zero };

    explicit PleromaSlider(Origin origin = Origin::Minimum)
        : QSlider(Qt::Horizontal), m_origin(origin) {}

protected:
    void paintEvent(QPaintEvent* event) override
    {
        if (Armistice::prefersHighContrast() || !isEnabled()) {
            QSlider::paintEvent(event);
            return;
        }

        QStyleOptionSlider option;
        initStyleOption(&option);
        const QRectF groove = style()->subControlRect(QStyle::CC_Slider, &option,
                                                      QStyle::SC_SliderGroove, this);
        // Share QSlider's hit geometry so the painted grip follows the drag target.
        const auto handleX = [this, &option](int position) {
            QStyleOptionSlider positioned = option;
            positioned.sliderPosition = position;
            const QRectF handle = style()->subControlRect(QStyle::CC_Slider, &positioned,
                                                          QStyle::SC_SliderHandle, this);
            return handle.center().x();
        };
        const qreal current = handleX(sliderPosition());
        const qreal origin = handleX(m_origin == Origin::Zero ? toSlider(0.0) : minimum());
        const qreal y = groove.center().y();
        const QColor track("#6a6470"), fill("#7bc49a"), marker("#b5a1ec");

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(track, 3, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(groove.left() + 1.5, y), QPointF(groove.right() - 1.5, y));
        if (current != origin) {
            painter.setPen(QPen(fill, 3, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(QPointF(origin, y), QPointF(current, y));
        }
        if (m_origin == Origin::Zero) {
            painter.setPen(QPen(marker, 1.5));
            painter.drawLine(QPointF(origin, y - 5.5), QPointF(origin, y + 5.5));
        }

        const bool hover = option.state.testFlag(QStyle::State_MouseOver)
            && option.activeSubControls.testFlag(QStyle::SC_SliderHandle);
        const QColor handle = isSliderDown() ? QColor("#aab9af")
                             : hover ? QColor("#edf1ee") : QColor("#d9ddd9");
        painter.setPen(QColor("#25222a"));
        painter.setBrush(handle);
        painter.drawRoundedRect(QRectF(current - 4, y - 6, 8, 12), 2.5, 2.5);
        if (hasFocus()) {
            painter.setPen(QPen(marker, 1.2));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(current - 5, y - 7.5, 10, 15), 3, 3);
        }
    }

private:
    const Origin m_origin;
};

}

SolutorStudio::SolutorStudio(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("PLEROMA // The Solver");
    applyWindowPreset(this, WindowPreset::Canvas);
    armisticeFramelessSetup(this);
    setStatusBar(nullptr);
    setAttribute(Qt::WA_TranslucentBackground, false);
    setAttribute(Qt::WA_DeleteOnClose);   // QA-swarm fix: parentless window must self-delete on close (no leak; tears down m_recomputeTimer)

    QWidget *container = new QWidget;
    setCentralWidget(container);
    QVBoxLayout *rootLayout = new QVBoxLayout(container);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_titleBar = new ArmisticeTitleBar(this, "PLEROMA", IDENTITY_LAT);
    rootLayout->addWidget(m_titleBar);

    connect(m_titleBar, &ArmisticeTitleBar::minimizeClicked, this, [this]() {
        ArmisticeAnim::minimize(this);
    });
    connect(m_titleBar, &ArmisticeTitleBar::maximizeClicked, this, [this]() {
        if (isMaximized()) ArmisticeAnim::unmaximize(this);
        else               ArmisticeAnim::maximize(this);
    });
    connect(m_titleBar, &ArmisticeTitleBar::closeClicked, this, [this]() {
        ArmisticeAnim::closeFade(this);   // fade-to-void, mirror of minimize
    });

    QWidget *content = new QWidget;
    QHBoxLayout *contentLayout = new QHBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    rootLayout->addWidget(content, 1);

    const QColor identityC1 = Armistice::identityColors(IDENTITY_LAT).first;

    auto *sidebar = new ArmisticeSidebar(IDENTITY_LAT, 292);
    if (!Armistice::prefersHighContrast()) {
        const QColor rail(0x07, 0x06, 0x0a);
        sidebar->setStyleSheet(QStringLiteral(
            "ArmisticeSidebar { background: qradialgradient(cx:0.50, cy:0.08, radius:0.50,"
            " fx:0.50, fy:0.08, stop:0 %1, stop:0.46 %2, stop:0.90 %3, stop:1 %3);"
            " border:none; border-right:1px solid %4; }")
            .arg(toHex(Armistice::blend(rail, identityC1, 0.14)),
                 toHex(Armistice::blend(rail, identityC1, 0.04)), toHex(rail),
                 toHex(Armistice::blend(rail, identityC1, 0.35))));
    }
    auto *sideLayout = sidebar->contentLayout();
    contentLayout->addWidget(sidebar);

    buildSidebar(sideLayout, identityC1);

    m_canvas = new PleromaCanvas;
    m_canvas->setBackgroundColor(Palette::STYGIAN);
    contentLayout->addWidget(m_canvas, 1);

    connect(m_canvas, &PleromaCanvas::viewportChanged,
            this, &SolutorStudio::onViewportChanged);

    /* QA-swarm fix: save/export feedback overlay (matches alloy's pattern). */
    m_toast = new Toast(this);
    m_toast->updateThemeColor(identityC1);

    container->setStyleSheet(QString("background-color: %1;").arg(toHex(Palette::STYGIAN)));

    /* Debounced recompute: slider drags issue many change signals; we
       start a single-shot timer that fires ~120ms after the last event. */
    m_recomputeTimer.setSingleShot(true);
    m_recomputeTimer.setInterval(120);
    connect(&m_recomputeTimer, &QTimer::timeout, this, &SolutorStudio::recompute);

    m_renderWorker = std::make_unique<pleroma::RenderWorker>();
    connect(m_renderWorker.get(), &pleroma::RenderWorker::resultReady,
            this, &SolutorStudio::onRenderReady, Qt::QueuedConnection);

    ArmisticeGeometry::restore(this);

    /* Initial render: prefill with Mandelbrot default, no animation,
       just a static fully-rendered fractal awaiting user input. */
    onPresetChanged(pleroma::fractalDisplayName(pleroma::FractalType::MANDELBROT));
}

SolutorStudio::~SolutorStudio()
{
    stopRenderWorker();
}

void SolutorStudio::closeEvent(QCloseEvent *event)
{
    m_closing = true;
    m_recomputeTimer.stop();
    stopRenderWorker();
    QMainWindow::closeEvent(event);
}

/* =========================================================================
 * Sidebar construction
 * ========================================================================= */

void SolutorStudio::buildSidebar(QVBoxLayout *lay, const QColor &identityC1) {
    constexpr int readoutWidth = 54;
    constexpr int inlineLabelWidth = 38;
    const bool highContrast = Armistice::prefersHighContrast();
    const QString focusColor = Armistice::ensureContrast(identityC1, Palette::SERAPH, 3.0);

    /* Centered identity sigil */
    lay->addWidget(new Armistice::ArmisticeIdentityHeader("PLEROMA", IDENTITY_LAT));

    /* ---- Preset dropdown ---- */
    lay->addWidget(new ArmisticeSectionLabel("FRACTAL"));
    m_presetDropdown = new ArmisticeDropdown;
    m_presetDropdown->updateAccent(identityC1);
    QStringList names;
    for (int i = 0; i < static_cast<int>(pleroma::FractalType::NUM_FRACTALS); ++i) {
        names << pleroma::fractalDisplayName(static_cast<pleroma::FractalType>(i));
    }
    m_presetDropdown->addItems(names);
    m_presetDropdown->setCurrentText(pleroma::fractalDisplayName(pleroma::FractalType::MANDELBROT));
    connect(m_presetDropdown, &ArmisticeDropdown::currentTextChanged,
            this, &SolutorStudio::onPresetChanged);
    lay->addWidget(m_presetDropdown);

    /* ---- Parameter 1 ---- */
    m_param1Label = new QLabel("JULIA SEED RE");
    m_param1Label->setStyleSheet(QString(
        "font-family: 'Inter', 'Segoe UI'; font-size: 11px; font-weight: 700;"
        "letter-spacing: 2px; color: %1; background: transparent;"
    ).arg(toHex(Palette::CINIS)));
    lay->addWidget(m_param1Label);

    QWidget *p1Row = new QWidget;
    p1Row->setStyleSheet("background: transparent;");
    auto *p1L = new QHBoxLayout(p1Row); p1L->setContentsMargins(0,0,0,0); p1L->setSpacing(8);
    m_param1Slider = new PleromaSlider(PleromaSlider::Origin::Zero);
    m_param1Slider->setRange(0, 1000);
    m_param1Slider->setValue(toSlider(0.0));
    if (!highContrast) m_param1Slider->setStyleSheet(Armistice::sliderCss(Palette::VENENUM));
    connect(m_param1Slider, &QSlider::valueChanged, this, &SolutorStudio::onParam1Changed);
    m_param1Value = new QLabel("0.000");
    m_param1Value->setFixedWidth(readoutWidth);
    m_param1Value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_param1Value->setStyleSheet(QString(
        "font-family: 'JetBrains Mono', monospace; font-size: 12px;"
        "color: %1; background: transparent;"
    ).arg(toHex(Palette::PRUINA)));
    p1L->addWidget(m_param1Slider, 1);
    p1L->addWidget(m_param1Value);
    lay->addWidget(p1Row);

    /* ---- Parameter 2 ---- */
    m_param2Label = new QLabel("JULIA SEED IM");
    m_param2Label->setStyleSheet(QString(
        "font-family: 'Inter', 'Segoe UI'; font-size: 11px; font-weight: 700;"
        "letter-spacing: 2px; color: %1; background: transparent;"
    ).arg(toHex(Palette::CINIS)));
    lay->addWidget(m_param2Label);

    QWidget *p2Row = new QWidget;
    p2Row->setStyleSheet("background: transparent;");
    auto *p2L = new QHBoxLayout(p2Row); p2L->setContentsMargins(0,0,0,0); p2L->setSpacing(8);
    m_param2Slider = new PleromaSlider(PleromaSlider::Origin::Zero);
    m_param2Slider->setRange(0, 1000);
    m_param2Slider->setValue(toSlider(0.0));
    m_param2Slider->setStyleSheet(m_param1Slider->styleSheet());
    connect(m_param2Slider, &QSlider::valueChanged, this, &SolutorStudio::onParam2Changed);
    m_param2Value = new QLabel("0.000");
    m_param2Value->setFixedWidth(readoutWidth);
    m_param2Value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_param2Value->setStyleSheet(m_param1Value->styleSheet());
    p2L->addWidget(m_param2Slider, 1);
    p2L->addWidget(m_param2Value);
    lay->addWidget(p2Row);

    /* ---- Hue + Iter ---- */
    lay->addWidget(new ArmisticeSectionLabel("DETAIL & COLOR"));

    QWidget *hRow = new QWidget;
    hRow->setStyleSheet("background: transparent;");
    auto *hL = new QHBoxLayout(hRow); hL->setContentsMargins(0,0,0,0); hL->setSpacing(8);
    QLabel *hueKey = new QLabel("HUE");
    hueKey->setFixedWidth(inlineLabelWidth);
    hueKey->setStyleSheet(QString(
        "font-family: 'Inter'; font-size: 11px; font-weight: 700;"
        "letter-spacing: 2px; color: %1; background: transparent;"
    ).arg(toHex(Palette::CINIS)));
    m_hueSlider = new PleromaSlider;
    m_hueSlider->setAccessibleName(tr("Hue shift"));
    m_hueSlider->setRange(0, 1000);
    m_hueSlider->setValue(0);
    m_hueSlider->setStyleSheet(m_param1Slider->styleSheet());
    connect(m_hueSlider, &QSlider::valueChanged, this, &SolutorStudio::onHueChanged);
    m_hueValue = new QLabel("0.00");
    m_hueValue->setFixedWidth(readoutWidth);
    m_hueValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_hueValue->setStyleSheet(m_param1Value->styleSheet());
    hL->addWidget(hueKey);
    hL->addWidget(m_hueSlider, 1);
    hL->addWidget(m_hueValue);
    lay->addWidget(hRow);

    QWidget *iRow = new QWidget;
    iRow->setStyleSheet("background: transparent;");
    auto *iL = new QHBoxLayout(iRow); iL->setContentsMargins(0,0,0,0); iL->setSpacing(8);
    QLabel *iKey = new QLabel("ITER");
    iKey->setFixedWidth(inlineLabelWidth);
    iKey->setStyleSheet(hueKey->styleSheet());
    m_iterSlider = new PleromaSlider;
    m_iterSlider->setAccessibleName(tr("Iteration limit"));
    m_iterSlider->setRange(32, 2048);
    m_iterSlider->setValue(256);
    m_iterSlider->setStyleSheet(m_param1Slider->styleSheet());
    connect(m_iterSlider, &QSlider::valueChanged, this, &SolutorStudio::onIterChanged);
    m_iterValue = new QLabel("256");
    m_iterValue->setFixedWidth(readoutWidth);
    m_iterValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_iterValue->setStyleSheet(m_param1Value->styleSheet());
    iL->addWidget(iKey);
    iL->addWidget(m_iterSlider, 1);
    iL->addWidget(m_iterValue);
    lay->addWidget(iRow);

    /* ---- Commands ---- */
    const auto commandStyle = [&](bool primary) {
        const QColor accent = primary ? Palette::VENENUM : identityC1;
        const QColor surface = Armistice::blend(Palette::SERAPH, accent, primary ? 0.11 : 0.0);
        const QColor border = primary ? Armistice::blend(Palette::SERAPH, accent, 0.32)
                                      : Palette::EIGENGRAU;
        return QStringLiteral(
            "QPushButton { font-family:'Inter','Segoe UI'; font-size:11px; font-weight:%1;"
            " letter-spacing:1.5px; color:%2; background:%3;"
            " border:1px solid %4; border-radius:3px; padding:5px 12px; }"
            "QPushButton:hover { background:%5; }"
            "QPushButton:pressed { background:%6; }"
            "QPushButton:focus { border-color:%7; }"
            "QPushButton:disabled { color:%8; background:%9; border-color:%4; }")
            .arg(primary ? QStringLiteral("700") : QStringLiteral("600"),
                 toHex(primary ? Palette::PRUINA : Palette::ASPHODEL), toHex(surface), toHex(border),
                 toHex(Armistice::blend(surface, accent, 0.11)),
                 toHex(Armistice::blend(surface, accent, 0.20)), focusColor,
                 toHex(Palette::CINIS), toHex(Palette::SERAPH));
    };
    const QString primaryStyle = highContrast ? QString() : commandStyle(true);
    const QString secondaryStyle = highContrast ? QString() : commandStyle(false);
    const auto addCommand = [&](const QString &label, const QString &hint, auto action, bool primary = false) {
        auto *button = new QPushButton(label);
        button->setMinimumHeight(36);
        button->setCursor(Qt::PointingHandCursor);
        button->setToolTip(hint);
        button->setStyleSheet(primary ? primaryStyle : secondaryStyle);
        connect(button, &QPushButton::clicked, this, action);
        lay->addWidget(button);
        return button;
    };

    m_btnRecompute = addCommand(tr("RESOLVE"), tr("Render the current viewport (Enter)"),
                                &SolutorStudio::recompute, true);
    m_btnReset = addCommand(tr("RESET VIEWPORT"), tr("Reset pan and zoom for this fractal (R)"),
                            &SolutorStudio::resetViewport);

    /* ---- Metadata ---- */
    m_metaLabel = new QLabel("");
    m_metaLabel->setTextFormat(Qt::PlainText);
    m_metaLabel->setWordWrap(true);
    m_metaLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_metaLabel->setMinimumHeight(80);
    m_metaLabel->setStyleSheet(QString(
        "font-family: 'JetBrains Mono', monospace; font-size: 11px;"
        "color: %1; background: transparent;"
    ).arg(toHex(Palette::CINIS)));
    auto* viewportDetails = new Armistice::ArmisticeDisclosure("VIEWPORT DETAILS", QString(), identityC1);
    viewportDetails->setToolTip(QStringLiteral("Viewport bounds and render coordinates"));
    viewportDetails->setBody(m_metaLabel);
    lay->addWidget(viewportDetails);

    lay->addStretch(1);
    m_btnSave = addCommand(tr("SAVE PRESET"), tr("Save the current fractal settings (Ctrl+S)"),
                            &SolutorStudio::savePreset);
    m_btnExport = addCommand(tr("EXPORT PNG"), tr("Export the current render as PNG (Ctrl+E)"),
                              &SolutorStudio::exportPng);
}

/* =========================================================================
 * Parameter wiring
 * ========================================================================= */

void SolutorStudio::onPresetChanged(const QString &text) {
    /* Resolve text back to FractalType. */
    for (int i = 0; i < static_cast<int>(pleroma::FractalType::NUM_FRACTALS); ++i) {
        const pleroma::FractalType t = static_cast<pleroma::FractalType>(i);
        if (pleroma::fractalDisplayName(t) == text) {
            m_type = t;
            const auto &pre = pleroma::preset(t);
            m_p1 = pre.p1;
            m_p2 = pre.p2;
            m_maxIter = pre.maxIter;
            m_hueShift = pre.hueShift;

            QSignalBlocker b1(m_param1Slider);
            QSignalBlocker b2(m_param2Slider);
            QSignalBlocker bh(m_hueSlider);
            QSignalBlocker bi(m_iterSlider);
            m_param1Slider->setValue(toSlider(m_p1));
            m_param2Slider->setValue(toSlider(m_p2));
            m_hueSlider->setValue(static_cast<int>(m_hueShift * 1000.0));
            m_iterSlider->setValue(m_maxIter);

            m_param1Value->setText(QString::number(m_p1, 'f', 3));
            m_param2Value->setText(QString::number(m_p2, 'f', 3));
            m_hueValue->setText(QString::number(m_hueShift, 'f', 2));
            m_iterValue->setText(QString::number(m_maxIter));

            updateParamLabels();
            m_canvas->setViewport(pre.xMin, pre.xMax, pre.yMin, pre.yMax);
            recompute();
            return;
        }
    }
}

void SolutorStudio::onParam1Changed(int value) {
    m_p1 = fromSlider(value);
    m_param1Value->setText(QString::number(m_p1, 'f', 3));
    scheduleRecompute();
}

void SolutorStudio::onParam2Changed(int value) {
    m_p2 = fromSlider(value);
    m_param2Value->setText(QString::number(m_p2, 'f', 3));
    scheduleRecompute();
}

void SolutorStudio::onHueChanged(int value) {
    m_hueShift = static_cast<double>(value) / 1000.0;
    m_hueValue->setText(QString::number(m_hueShift, 'f', 2));
    scheduleRecompute();
}

void SolutorStudio::onIterChanged(int value) {
    m_maxIter = value;
    m_iterValue->setText(QString::number(m_maxIter));
    scheduleRecompute();
}

void SolutorStudio::onViewportChanged(double, double, double, double) {
    scheduleRecompute();
}

void SolutorStudio::resetViewport() {
    const auto &pre = pleroma::preset(m_type);
    m_canvas->setViewport(pre.xMin, pre.xMax, pre.yMin, pre.yMax);
    recompute();
}

void SolutorStudio::updateParamLabels() {
    const auto &pre = pleroma::preset(m_type);
    m_param1Label->setText(pre.paramLabel1);
    m_param2Label->setText(pre.paramLabel2);
    m_param1Slider->setAccessibleName(m_param1Label->text());
    m_param2Slider->setAccessibleName(m_param2Label->text());
}

void SolutorStudio::updateMetaPanel() {
    double xMin, xMax, yMin, yMax;
    m_canvas->getViewport(xMin, xMax, yMin, yMax);
    const double cx = 0.5 * (xMin + xMax);
    const double cy = 0.5 * (yMin + yMax);
    const double zoom = 3.5 / std::max(1e-30, xMax - xMin);
    const QString meta = QString(
        "FAMILY : %1\n"
        "CENTER : (%2, %3)\n"
        "ZOOM   : %4x\n"
        "MAXIT  : %5\n"
        "HUE    : %6"
    ).arg(pleroma::fractalFamily(m_type))
     .arg(cx, 0, 'g', 4)
     .arg(cy, 0, 'g', 4)
     .arg(zoom, 0, 'g', 3)
     .arg(m_maxIter)
     .arg(m_hueShift, 0, 'f', 2);
    m_metaLabel->setText(meta);
}

/* =========================================================================
 * Compute + render
 * ========================================================================= */

void SolutorStudio::scheduleRecompute()
{
    if (m_closing || !m_renderWorker) return;
    if (m_btnExport) m_btnExport->setEnabled(false);
    m_requestedEpoch = m_renderWorker->invalidate();
    m_recomputeTimer.start();
}

void SolutorStudio::recompute() {
    m_recomputeTimer.stop();
    if (m_closing || !m_renderWorker) return;
    if (m_btnExport) m_btnExport->setEnabled(false);

    const int w = std::max(64, m_canvas->width());
    const int h = std::max(64, m_canvas->height());
    double xMin, xMax, yMin, yMax;
    m_canvas->getViewport(xMin, xMax, yMin, yMax);

    pleroma::RenderRequest request;
    request.type = m_type;
    request.xMin = xMin;
    request.xMax = xMax;
    request.yMin = yMin;
    request.yMax = yMax;
    request.width = w;
    request.height = h;
    request.maxIter = m_maxIter;
    request.aaLevel = 1;
    request.p1 = m_p1;
    request.p2 = m_p2;
    request.hueShift = m_hueShift;
    request.background = Palette::STYGIAN;

    m_requestedEpoch = m_renderWorker->submit(std::move(request));
    updateMetaPanel();
}

void SolutorStudio::onRenderReady(pleroma::RenderResult result)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (m_closing || !m_renderWorker ||
        !pleroma::RenderWorker::ownsEpoch(result.epoch, m_requestedEpoch) ||
        !pleroma::RenderWorker::ownsEpoch(result.epoch,
                                          m_renderWorker->latestEpoch())) {
        return;
    }

    if (result.status == pleroma::RenderStatus::Success &&
        !result.image.isNull()) {
        m_canvas->setImage(result.image);
        m_displayedEpoch = result.epoch;
        if (m_btnExport) m_btnExport->setEnabled(true);
        return;
    }

    if ((result.status == pleroma::RenderStatus::InvalidRequest ||
         result.status == pleroma::RenderStatus::Failed) && m_toast) {
        const QString detail = result.error.isEmpty()
            ? QStringLiteral("UNKNOWN RENDER ERROR")
            : result.error.toUpper();
        m_toast->show(QStringLiteral("RESOLVE FAILED: %1").arg(detail));
    }
}

void SolutorStudio::stopRenderWorker()
{
    if (!m_renderWorker) return;
    if (m_btnExport) m_btnExport->setEnabled(false);
    m_requestedEpoch = m_renderWorker->invalidate();
    m_renderWorker->shutdown();
}

/* =========================================================================
 * Save + export
 * ========================================================================= */

void SolutorStudio::savePreset() {
    const QString stamp =
        pleroma::presetTimestampToken(QDateTime::currentDateTime());
    const QString outDir = Armistice::Paths::exportPath(QStringLiteral("CANON/MATERIA/APP/PLEROMA/PRESETS"));
    if (outDir.isEmpty()) { QMessageBox::warning(this, "Export unavailable", "No writable export directory is available. Check user-profile permissions."); return; }

    double xMin, xMax, yMin, yMax;
    m_canvas->getViewport(xMin, xMax, yMin, yMax);

    QJsonObject obj;
    obj["type"]       = pleroma::fractalName(m_type);
    obj["family"]     = pleroma::fractalFamily(m_type);
    obj["type_index"] = static_cast<int>(m_type);
    obj["p1"]         = m_p1;
    obj["p2"]         = m_p2;
    obj["max_iter"]   = m_maxIter;
    obj["hue_shift"]  = m_hueShift;
    obj["x_min"]      = xMin;
    obj["x_max"]      = xMax;
    obj["y_min"]      = yMin;
    obj["y_max"]      = yMax;
    obj["timestamp"]  = stamp;
    obj["identity"]   = IDENTITY_LAT;
    obj["version"]    = 1;

    const QString filename = QString("PRESET_%1_%2.json")
        .arg(QString(pleroma::fractalName(m_type))
             .replace(QRegularExpression("[^A-Za-z0-9_-]"), "_"))
        .arg(stamp);
    const QString path = outDir + "/" + filename;

    const pleroma::PresetSaveResult result =
        pleroma::savePresetDocument(QJsonDocument(obj), path);
    if (!result.succeeded) {
        if (m_toast) m_toast->show(QString("SAVE FAILED: %1").arg(result.error));
        return;
    }
    if (m_toast) {
        m_toast->show(QString("SAVED: %1").arg(QFileInfo(result.path).fileName()));
    }
}

void SolutorStudio::exportPng() {
    const auto exportIsCurrent = [this]() {
        return m_renderWorker && pleroma::mayExportFrame(
            m_displayedEpoch, m_requestedEpoch,
            m_renderWorker->latestEpoch(), m_canvas->hasImage());
    };
    if (!exportIsCurrent()) {
        if (m_toast) m_toast->show("EXPORT WAITING FOR CURRENT RENDER");
        return;
    }
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    const QString defaultName = QString("PLEROMA_%1_%2.png")
        .arg(QString(pleroma::fractalName(m_type)).replace(" ", "_"))
        .arg(stamp);
    const QString outDir = Armistice::Paths::exportPath(QStringLiteral("CANON/MATERIA/APP/PLEROMA"));
    if (outDir.isEmpty()) { QMessageBox::warning(this, "Export unavailable", "No writable export directory is available. Check user-profile permissions."); return; }
    QDir().mkpath(outDir);
    const QString path = QFileDialog::getSaveFileName(this,
        "Secure PNG", outDir + "/" + defaultName, "PNG Image (*.png)");
    if (path.isEmpty()) return;
    if (!exportIsCurrent()) {
        if (m_toast) m_toast->show("EXPORT ABORTED: RENDER CHANGED");
        return;
    }
    /* Atomic publication preserves any existing file when encoding or commit
       fails; surface the concrete failure instead of a generic write error. */
    QString exportError;
    if (m_canvas->exportPng(path, &exportError)) {
        if (m_toast) m_toast->show(QString("SECURED: %1").arg(QFileInfo(path).fileName()));
    } else if (m_toast) {
        if (exportError.isEmpty()) exportError = QStringLiteral("COULD NOT WRITE PNG");
        m_toast->show(QStringLiteral("EXPORT FAILED: %1").arg(exportError.toUpper()));
    }
}

/* =========================================================================
 * Key handling
 * ========================================================================= */

void SolutorStudio::keyPressEvent(QKeyEvent *event) {
    const int k = event->key();
    if (k == Qt::Key_Escape) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_lastEscTime < 500) { close(); return; }
        m_lastEscTime = now;
        return;
    }
    if (k == Qt::Key_X && !(event->modifiers() & Qt::ControlModifier)) {
        close(); return;
    }
    if (k == Qt::Key_F || k == Qt::Key_F11) {
        if (isFullScreen()) showNormal(); else showFullScreen();
        return;
    }
    if ((k == Qt::Key_Return || k == Qt::Key_Enter)) {
        recompute(); return;
    }
    if (k == Qt::Key_R && !(event->modifiers() & Qt::ControlModifier)) {
        resetViewport(); return;
    }
    if (k == Qt::Key_S && (event->modifiers() & Qt::ControlModifier)) {
        savePreset(); return;
    }
    if (k == Qt::Key_E && (event->modifiers() & Qt::ControlModifier)) {
        exportPng(); return;
    }
    QMainWindow::keyPressEvent(event);
}

void SolutorStudio::applySpeedStyles() { /* placeholder for future */ }

#ifdef _WIN32
bool SolutorStudio::nativeEvent(const QByteArray &eventType, void *message, qintptr *result) {
    return QMainWindow::nativeEvent(eventType, message, result);
}
#endif
