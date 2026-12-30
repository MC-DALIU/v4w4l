// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "DaemonClient.h"
#include "EqPresetStore.h"
#include "MeterClient.h"
#include "MeterBallistics.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QTimer>
#include <QMainWindow>
#include <QMap>
#include <functional>
class QListWidget;
class QStackedWidget;
class QCheckBox;
class QLabel;
class QGroupBox;
class QFormLayout;
class QComboBox;
class QLineEdit;
class QListWidgetItem;
class QSystemTrayIcon;
class QAction;
class QJsonObject;
class QCloseEvent;
class QResizeEvent;
class QPushButton;
class QProgressBar;
class GuiUiTest;
namespace v4w::gui {
class ParameterControl;
class EqEditor;
class StereoMeter;
class DebugDialog;
class MainWindow : public QMainWindow {
public:
    explicit MainWindow(bool connectDaemon = true, QWidget *parent = nullptr, bool startHidden = false);
    bool trayAvailable() const { return tray_ != nullptr; }
    bool trayPending() const { return trayAttachPending_; }
    void showFromTray();
    // Login autostart entry (~/.config/autostart/v4w-gui.desktop). The
    // V4W_AUTOSTART_DIR environment variable overrides the directory in tests.
    static QString autostartFilePath();
    bool startAtLogin() const;
    void setStartAtLogin(bool enabled);
    bool closeToTray() const { return closeToTray_; }
    void setCloseToTray(bool enabled);
    void setPage(int page);
    void updateNavigationSpacer();
    // Debug console: exposed via --debug or seven clicks on the version label.
    void openDebugConsole();
    // Read-only/offline injection for offscreen visual regression tests.
    void previewState(const QJsonObject &state);
    // Nav/page order. Kept explicit so tests and the offline-guard logic do
    // not depend on "the settings page is the last one".
    enum Page { EqPage = 0, TonePage, DynamicsPage, SpacePage, ConvolutionPage,
                PresetPage, SettingsPage, AboutPage, PageCount };
    static constexpr int pageCount = PageCount;
private:
    struct Binding { QWidget *widget; std::function<void(const QJsonValue &)> apply; };
    QWidget *makeEqPage();
    QWidget *makeTonePage();
    QWidget *makeDynamicsPage();
    QWidget *makeSpacePage();
    QWidget *makeConvolutionPage();
    QWidget *makePresetPage();
    QWidget *makeSettingsPage();
    QWidget *makeAboutPage();
    QWidget *page(const QString &title,const QString &description);
    QGroupBox *card(QWidget *page,const QString &title);
    QCheckBox *toggle(QFormLayout *form,const QString &label,const QString &field);
    ParameterControl *parameter(QFormLayout *form,const QString &label,const QString &field,
                               double minimum,double maximum,double step,double def,const QString &unit={},
                               std::function<double(double)> encode={},std::function<double(double)> decode={});
    QComboBox *choice(QFormLayout *form,const QString &label,const QString &field,const QStringList &choices);
    void edit(const QString &field,const QJsonValue &value);
    void applyState(const QJsonObject &state);
    void setReady(bool ready);
    void setModified(bool modified);
    void saveGlobal(bool compatibility=false);
    void saveGlobalToPath(const QString &path,bool compatibility);
    // Overwrite the file this sound came from; falls back to Save As when the
    // GUI never saw a source path (for example right after a restart).
    void resetAllEffects(bool ask=true);
    void saveCurrent();
    void saveAs();
    QString defaultPresetFileName() const;
    void rememberPreset(const QString &path);
    friend class ::GuiUiTest;
    void loadGlobal(const QString &path);
    void report(const QString &message);
    void runChannelTest();
    void updateMeters();
    void restartBackend();
    QWidget *audioSettings_ = nullptr, *quantumSettings_ = nullptr, *outputFormatSettings_ = nullptr;
    QPushButton *restartButton_ = nullptr, *refreshButton_ = nullptr;
    QLabel *restartStatus_ = nullptr;
    void setupTray();
    void refreshOutputFormats();
    void updateOutputStateLabels();
    void updateSampleRateOptions();
    void submitSampleRate(int rate);
    void requestAutoRestart(const QString &reason);
    void maybeAutoRestart();
    void registerVersionClick();
    void updateTrayPreferencesUi();
    void showWarningBanner(const QString &text, const QString &tooltip = {}, bool fromOtherDsp = false);
    void clearWarningBanner();
    void toggleWindowVisibility();
    void updateControlAvailability();
    void finishBackendRestart(const QString &message);
    QTimer restartTimer_;
    bool restarting_ = false, waitingForBackend_ = false;
    DaemonClient client_;
    MeterClient meterClient_;
    QTimer meterAnimation_;
    QElapsedTimer meterClock_;
    double meterSampleRate_=0;
    bool meterTelemetrySeen_=false;
protected:
    void closeEvent(QCloseEvent *event) override;
    bool event(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
private:
    QMap<QString,Binding> bindings_;
    QListWidget *navigation_;
    // The About entry lives in the same list (so it inherits the exact same
    // frame/selection styling) but sits below a non-interactive spacer row that
    // stretches to fill the viewport.
    QListWidgetItem *navSpacer_=nullptr;
    int navSpacerRow_=-1;
    bool adjustingNavSpacer_=false;
    QStackedWidget *pages_;
    EqEditor *eq_;
    QCheckBox *bypass_;
    QLabel *presetName_,*modifiedLabel_,*controlStatus_,*routeStatus_,*meterStatus_,*revisionStatus_,*quantumStatus_;
    QLabel *envStatus_=nullptr,*envTarget_=nullptr,*envEngine_=nullptr;
    QLabel *sampleRateStatus_=nullptr,*outputFormatStatus_=nullptr;
    QString configuredOutputFormat_="AUTO", lastTargetForFormats_;
    QString detectedSink_, detectedCurrentFormat_, detectedCurrentRate_;
    QStringList detectedFormats_;
    QList<int> detectedRates_;
    bool formatsTargetSeen_=false, autoRateDetectPending_=false, detectingOutputFormats_=false;
    bool autoRestartPending_=false, refreshFormatsAfterRestart_=false;
    QString autoRestartReason_;
    QLineEdit *irPath_=nullptr;
    QPushButton *save_;
    QComboBox *quantum_, *scene_, *sampleRate_ = nullptr, *outputFormat_ = nullptr, *footerSampleRate_ = nullptr;
    QLabel *targetLabel_,*warningLabel_;
    QLabel *versionLabel_=nullptr;
    QPushButton *warningDismiss_=nullptr;
    StereoMeter *inputMeter_=nullptr,*outputMeter_=nullptr;
    DebugDialog *debugDialog_=nullptr;
    quint64 editRevision_=0;
    QString presetPath_;
    QString targetDesc_;
    bool applying_=false,modified_=false,ready_=false;
    QSystemTrayIcon *tray_=nullptr;
    QAction *trayBypass_=nullptr,*trayAutostart_=nullptr,*trayClose_=nullptr;
    QCheckBox *closeToTrayCheck_=nullptr,*startAtLoginCheck_=nullptr;
    QTimer trayRetryTimer_;
    int trayRetryCount_=0;
    bool trayAttachPending_=false;
    bool closeToTray_=true,quitting_=false;
    bool otherDspBannerActive_=false,otherDspWarningDismissed_=false;
    QJsonObject lastState_;
    int versionClickCount_=0;
    QElapsedTimer versionClickClock_;
};
}
