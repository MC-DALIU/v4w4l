// SPDX-License-Identifier: GPL-3.0-only
#include "MainWindow.h"
#include "EqEditor.h"
#include "AdaptiveCards.h"
#include "ParameterControl.h"
#include "NavigationDelegate.h"
#include "DebugDialog.h"
#include "StereoMeter.h"
#include <QAction>
#include <algorithm>
#include <QApplication>
#include <QCloseEvent>
#include <QEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QSettings>
#include <QListWidget>
#include <QPainter>
#include <QPen>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QProgressBar>
#include <QScrollArea>
#include <QScreen>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
namespace {
// The navigation list draws its own slim rounded outline so the sidebar always
// has a defined edge. Breeze would otherwise drop the thin border as soon as
// the list takes focus and draw only an accent ring.
class NavigationList final : public QListWidget {
public:
    using QListWidget::QListWidget;
protected:
    void paintEvent(QPaintEvent *event) override {
        QListWidget::paintEvent(event);
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing,true);
        const bool focused=hasFocus();
        QPen pen(palette().color(focused?QPalette::Highlight:QPalette::Mid));
        pen.setWidthF(focused?1.6:1.0);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        const qreal inset=focused?1.5:1.0;
        painter.drawRoundedRect(QRectF(viewport()->rect()).adjusted(inset,inset,-inset,-inset),4.0,4.0);
    }
};
// The tray/window icon: prefer the installed theme icon, fall back to a drawn
// mark so a build-tree run is never blank in the tray.
QIcon appIcon() {
    QIcon icon=QIcon::fromTheme("io.github.v4w4l.V4W4L");
    if(!icon.isNull()) return icon;
    QPixmap pix(64,64);pix.fill(Qt::transparent);
    QPainter p(&pix);p.setRenderHint(QPainter::Antialiasing,true);
    p.setPen(Qt::NoPen);p.setBrush(QColor("#2bb3a3"));
    p.drawRoundedRect(QRectF(2,2,60,60),14,14);
    QFont font=QApplication::font();font.setBold(true);font.setPixelSize(38);p.setFont(font);
    p.setPen(QColor("#0e2b28"));p.drawText(pix.rect(),Qt::AlignCenter,"W");
    return QIcon(pix);
}
// Quoted for a .desktop Exec key (spaces in a build-tree path still work).
QString execQuoted(const QString &program) {
    QString escaped=program;escaped.replace("\\","\\\\").replace("\"","\\\"");
    return "\""+escaped+"\"";
}
}  // namespace
namespace v4w::gui {
MainWindow::MainWindow(bool connectDaemon,QWidget *parent,bool startHidden):QMainWindow(parent),client_(this) {
    setWindowTitle("V4W4L · 音频控制台");
    setMinimumSize(900,600);
    QSize initialSize(1100,760);
    if (const auto *screen = QGuiApplication::primaryScreen()) {
        const QSize available = screen->availableGeometry().size() - QSize(24,64);
        initialSize = initialSize.boundedTo(available).expandedTo(minimumSize());
    }
    resize(initialSize);
    auto *central=new QWidget; auto *root=new QVBoxLayout(central); root->setContentsMargins(16,12,16,10);root->setSpacing(12);
    auto *top=new QHBoxLayout; auto *brand=new QLabel("<b>V4W4L</b>");auto f=brand->font();f.setPointSize(f.pointSize()+5);brand->setFont(f);
    presetName_=new QLabel("当前音效 · 未命名");presetName_->setObjectName("presetName");modifiedLabel_=new QLabel;
    save_=new QPushButton("保存");save_->setObjectName("saveGlobal");save_->setToolTip("覆盖当前预设文件；没有来源文件时等同“另存为”。");
    auto *saveAs_=new QPushButton("另存为…");saveAs_->setObjectName("saveAs");
    bypass_=new QCheckBox("全局旁路");bypass_->setObjectName("bypass");
    top->addWidget(brand);top->addSpacing(14);top->addWidget(presetName_);top->addWidget(modifiedLabel_);top->addStretch();top->addWidget(save_);top->addWidget(saveAs_);top->addWidget(bypass_);root->addLayout(top);
    {
        // Remember which preset file the user last opened or saved, so a
        // restart does not silently rename the current sound to "未命名".
        const QString last=QSettings("V4W4L","v4w-gui").value("ui/lastPreset").toString();
        if(!last.isEmpty()&&QFileInfo::exists(last)){presetPath_=last;presetName_->setText("当前音效 · "+QFileInfo(last).completeBaseName());}
    }
    auto *body=new QHBoxLayout;
    auto *sidebar=new QWidget;sidebar->setObjectName("sidebar");sidebar->setFixedWidth(122);
    auto *sidebarLayout=new QVBoxLayout(sidebar);sidebarLayout->setContentsMargins(0,0,0,0);sidebarLayout->setSpacing(10);
    navigation_=new NavigationList;
    navigation_->setObjectName("navigation");
    navigation_->setFrameShape(QFrame::NoFrame);
    navigation_->setItemDelegate(new NavigationDelegate(navigation_));
    // Not uniform: the spacer row before "关于" is deliberately taller so it can
    // push that entry to the bottom of the list.
    navigation_->setUniformItemSizes(false);
    navigation_->addItems({"均衡器","音色","动态","空间","卷积","预设","设置"});
    navigation_->setSpacing(4);
    // A spacer row pushes the About entry to the bottom of the same list. Using
    // one list keeps the frame, rounded corners and selection colours identical;
    // a second list looked like a different widget under the KDE style.
    navSpacer_=new QListWidgetItem;
    navSpacer_->setFlags(Qt::NoItemFlags);
    navigation_->addItem(navSpacer_);
    navSpacerRow_=navigation_->count()-1;
    navigation_->addItem("关于");
    navigation_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // The spacer has to follow the viewport, not just the window: the list gets
    // its final height after the central layout runs.
    navigation_->viewport()->installEventFilter(this);
    sidebarLayout->addWidget(navigation_,1);
    // Restore GUI-local window preferences before building the Settings page so
    // the checkboxes reflect the saved choice from the start.
    closeToTray_=QSettings().value("ui/closeToTray",true).toBool();
    pages_=new QStackedWidget;pages_->setObjectName("pages");
    const QList<QWidget *> content{makeEqPage(),makeTonePage(),makeDynamicsPage(),makeSpacePage(),makeConvolutionPage(),makePresetPage(),makeSettingsPage(),makeAboutPage()};
    for(auto *w:content) { auto *scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setWidget(w);pages_->addWidget(scroll); }
    body->addWidget(sidebar);body->addWidget(pages_,1);
    auto *warningRow=new QHBoxLayout;warningLabel_=new QLabel;warningLabel_->setObjectName("warningBanner");warningLabel_->setWordWrap(true);warningLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);warningLabel_->hide();
    warningLabel_->setStyleSheet("QLabel#warningBanner{background:#b3261e;color:#ffffff;border-radius:6px;padding:6px 10px;}");
    warningDismiss_=new QPushButton("清除提示");warningDismiss_->setObjectName("dismissWarning");warningDismiss_->hide();warningRow->addWidget(warningLabel_,1);warningRow->addWidget(warningDismiss_);root->addLayout(warningRow);root->addLayout(body,1);
    connect(warningDismiss_,&QPushButton::clicked,this,[this]{
        if(otherDspBannerActive_) otherDspWarningDismissed_=true;
        clearWarningBanner();
    });
    client_.onWarning=[this](const QString &text,const QString &code){
        // The daemon's own text is English (it also ends up in logs and the
        // CLI); known codes get a Chinese summary and keep the raw text as a
        // tooltip so nothing is lost when reporting a bug.
        QString shown=text;
        if(code=="ir_missing") shown="预设引用的脉冲响应（IR）无法加载，卷积已关闭；其余效果照常生效。";
        else if(code=="state_save_failed") shown="参数已生效，但自动保存状态失败；重启 v4wd 后可能回到上次保存的设置。";
        showWarningBanner("⚠ "+shown,text,false);
    };
    auto *footer=new QHBoxLayout;auto *statusColumn=new QVBoxLayout;
    auto *connectionRow=new QHBoxLayout;
    controlStatus_=new QLabel("未连接控制端");controlStatus_->setObjectName("controlStatus");routeStatus_=new QLabel("路由：—");routeStatus_->setObjectName("routeStatus");
    connectionRow->addWidget(controlStatus_);connectionRow->addWidget(routeStatus_);connectionRow->addStretch();statusColumn->addLayout(connectionRow);
    meterStatus_=new QLabel("引擎采样率");revisionStatus_=new QLabel("处理状态：—");
    targetLabel_=new QLabel("输出设备：—");targetLabel_->setObjectName("targetDevice");targetLabel_->setWordWrap(true);targetLabel_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    footerSampleRate_=new QComboBox;footerSampleRate_->setObjectName("footerSampleRate");
    for(int rate:{44100,48000,88200,96000,176400,192000,352800,384000})
        footerSampleRate_->addItem(QString::number(rate)+" Hz",rate);
    footerSampleRate_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    footerSampleRate_->setToolTip("快速切换引擎采样率；更改后会自动重启后端。");
    auto *meterRow=new QHBoxLayout;meterRow->setContentsMargins(0,0,0,0);meterRow->setSpacing(8);
    meterRow->addWidget(meterStatus_);meterRow->addWidget(footerSampleRate_);meterRow->addStretch();
    statusColumn->addWidget(targetLabel_);statusColumn->addLayout(meterRow);statusColumn->addWidget(revisionStatus_);
    footer->addLayout(statusColumn,1);
    inputMeter_=new StereoMeter("输入 · dBFS");outputMeter_=new StereoMeter("输出 · dBFS");
    inputMeter_->setObjectName("inputStereoMeter");outputMeter_->setObjectName("outputStereoMeter");
    footer->addWidget(inputMeter_,1);footer->addWidget(outputMeter_,1);footer->setSpacing(14);root->addLayout(footer);
    setCentralWidget(central);
    connect(navigation_,&QListWidget::currentRowChanged,this,[this](int row){
        if(row<0)return;
        if(row==navSpacerRow_)return;   // the spacer never owns a page
        pages_->setCurrentIndex(row>navSpacerRow_?AboutPage:row);
    });
    navigation_->setCurrentRow(0);
    // Start with the sidebar focused so its focus ring is visible at launch
    // instead of appearing only after the first click.
    navigation_->setFocus();
    updateNavigationSpacer();
    bindings_.insert("bypass",{bypass_,[this](auto v){QSignalBlocker b(bypass_);bypass_->setChecked(v.toBool());}});
    connect(bypass_,&QCheckBox::toggled,this,[this](bool v){edit("bypass",v);});connect(save_,&QPushButton::clicked,this,&MainWindow::saveCurrent);connect(saveAs_,&QPushButton::clicked,this,&MainWindow::saveAs);
    client_.onState=[this](const auto &state){applyState(state);};
    client_.onReady=[this](bool ready){setReady(ready);};
    client_.onStatus=[this](const auto &status){report(status);};
    client_.onPending=[this](bool pending){
        if(pending&&!restarting_)controlStatus_->setText("正在提交/确认参数…");
        updateControlAvailability();
        if(!pending)QTimer::singleShot(0,this,[this]{maybeAutoRestart();});
    };
    connect(footerSampleRate_,&QComboBox::currentIndexChanged,this,[this](int){
        if(applying_||!ready_||restarting_)return;
        submitSampleRate(footerSampleRate_->currentData().toInt());
    });
    controlStatus_->setToolTip("控制端同步只表示已读取后端状态，不保证应用音频经过效果链。");
    restartTimer_.setSingleShot(true);
    connect(&restartTimer_,&QTimer::timeout,this,[this]{
        finishBackendRestart("服务重启命令已完成，但未能重新同步后端。请检查 v4w.service 的用户日志。");
    });
    setReady(false);
    meterClient_.onStereoPeaks=[this](float il,float ir,float ol,float oright){meterTelemetrySeen_=true;inputMeter_->observe(il,ir);outputMeter_->observe(ol,oright);};
    meterClient_.onUnavailable=[this]{inputMeter_->setAvailable(false);outputMeter_->setAvailable(false);};
    meterAnimation_.setInterval(33);
    connect(&meterAnimation_,&QTimer::timeout,this,[this]{updateMeters();});
    trayRetryTimer_.setSingleShot(true);
    trayRetryTimer_.setInterval(1000);
    connect(&trayRetryTimer_,&QTimer::timeout,this,[this]{setupTray();});
    meterClock_.start();meterAnimation_.start();
    setupTray();
    if(startHidden&&!trayAttachPending_&&!tray_) show();
    else if(startHidden) hide();
    if(connectDaemon) {
        QString runtime=qEnvironmentVariable("XDG_RUNTIME_DIR");if(runtime.isEmpty())runtime="/tmp";
        client_.start(runtime+"/v4w.sock");
        meterClient_.start(runtime+"/v4w.sock");
    }
}
void MainWindow::updateNavigationSpacer() {
    if(!navSpacer_||!navigation_||adjustingNavSpacer_)return;
    const int spacerRow=navigation_->row(navSpacer_);
    if(spacerRow<0)return;
    adjustingNavSpacer_=true;
    // QListView applies the spacing on both sides of every row, so the fixed
    // part is: top/bottom margins + all row heights + 2*spacing between rows.
    const int spacing=navigation_->spacing();
    int fixed=2*spacing+2*spacing*(navigation_->count()-1);
    for(int i=0;i<navigation_->count();++i) {
        if(i==spacerRow)continue;
        fixed+=navigation_->sizeHintForRow(i);
    }
    const int available=navigation_->viewport()->height();
    navSpacer_->setSizeHint(QSize(0,std::max(0,available-fixed)));
    adjustingNavSpacer_=false;
}
void MainWindow::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    updateNavigationSpacer();
}
bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if(navigation_&&watched==navigation_->viewport()&&event->type()==QEvent::Resize)
        updateNavigationSpacer();
    if(versionLabel_&&watched==versionLabel_&&event->type()==QEvent::MouseButtonRelease) {
        auto *mouse=static_cast<QMouseEvent *>(event);
        if(mouse->button()==Qt::LeftButton) registerVersionClick();
    }
    return QMainWindow::eventFilter(watched,event);
}

void MainWindow::registerVersionClick() {
    // Seven clicks, each within 2 s of the previous one, unlock the console.
    if(versionClickClock_.isValid()&&versionClickClock_.elapsed()>2000) versionClickCount_=0;
    versionClickClock_.restart();
    if(++versionClickCount_>=7) {
        versionClickCount_=0;
        openDebugConsole();
    }
}

static bool isSupportedSampleRate(int rate) {
    return rate==44100||rate==48000||rate==88200||rate==96000||
           rate==176400||rate==192000||rate==352800||rate==384000;
}

void MainWindow::updateOutputStateLabels() {
    const int active=lastState_.value("sample_rate").toInt(0);
    const int configured=lastState_.value("configured_sample_rate").toInt(active);
    if(sampleRateStatus_){
        QString text=active>0
            ?(configured!=active?QString("当前引擎 %1 Hz · 已保存 %2 Hz（需重启后端生效）").arg(active).arg(configured)
                                :QString("当前引擎 %1 Hz").arg(active))
            :QString("当前引擎采样率 —");
        const int detectedRate=detectedCurrentRate_.toInt(0);
        if(detectedRate>0&&active>0&&detectedRate!=active)
            text+=QString(" · 输出设备 %1 Hz").arg(detectedRate);
        sampleRateStatus_->setText(text);
    }
    if(outputFormatStatus_){
        if(detectingOutputFormats_){
            outputFormatStatus_->setText("正在检测新输出设备格式…");
        }else{
            QString detail=QString("当前输出设备：%1 · 当前格式 %2 · %3 Hz")
                .arg(detectedSink_.isEmpty()?QString("—"):detectedSink_,
                     detectedCurrentFormat_.isEmpty()?QString("—"):detectedCurrentFormat_,
                     detectedCurrentRate_.isEmpty()?QString("—"):detectedCurrentRate_);
            if(!detectedFormats_.isEmpty())detail+=" · 支持 "+detectedFormats_.join("/");
            outputFormatStatus_->setText(detectedSink_.isEmpty()&&detectedCurrentFormat_.isEmpty()&&detectedCurrentRate_.isEmpty()
                ?QString("当前输出格式 —") : detail);
        }
    }
    if(footerSampleRate_){
        QSignalBlocker block(footerSampleRate_);
        const int shown=configured>0?configured:active;
        const int index=footerSampleRate_->findData(shown);
        if(index>=0)footerSampleRate_->setCurrentIndex(index);
        footerSampleRate_->setToolTip(active>0
            ?QString("当前引擎 %1 Hz · 已保存 %2 Hz；更改后自动重启后端").arg(active).arg(configured>0?configured:active)
            :QString("切换引擎采样率；更改后自动重启后端"));
    }
    if(meterStatus_)meterStatus_->setToolTip(
        active>0?QString("当前引擎采样率 %1 Hz").arg(active):QString("引擎采样率 —"));
}

void MainWindow::updateSampleRateOptions() {
    const int active=lastState_.value("sample_rate").toInt(0);
    const int configured=lastState_.value("configured_sample_rate").toInt(active);
    QList<int> rates=detectedRates_;
    if(rates.isEmpty()){
        for(int rate:{44100,48000,88200,96000,176400,192000,352800,384000})rates<<rate;
    }
    auto fill=[&](QComboBox *combo){
        if(!combo)return;
        QSignalBlocker block(combo);
        combo->clear();
        for(int rate:rates)combo->addItem(QString::number(rate)+" Hz",rate);
        // Keep the saved/active value visible while a newly detected device
        // is about to be switched; it is removed again after the refresh.
        for(int extra:{configured,active}){
            if(extra>0&&combo->findData(extra)<0)
                combo->addItem(QString::number(extra)+" Hz（当前设备可能不支持）",extra);
        }
        const int shown=configured>0?configured:active;
        const int index=combo->findData(shown);
        if(index>=0)combo->setCurrentIndex(index);
    };
    fill(sampleRate_);
    fill(footerSampleRate_);
}

void MainWindow::requestAutoRestart(const QString &reason) {
    autoRestartPending_=true;
    autoRestartReason_=reason;
    QTimer::singleShot(0,this,[this]{maybeAutoRestart();});
}

void MainWindow::maybeAutoRestart() {
    if(!autoRestartPending_||restarting_||waitingForBackend_||!client_.synchronized()||client_.pending())
        return;
    autoRestartPending_=false;
    refreshFormatsAfterRestart_=true;
    if(!autoRestartReason_.isEmpty())report(autoRestartReason_);
    restartBackend();
}

void MainWindow::submitSampleRate(int rate) {
    if(applying_||!ready_||restarting_||rate<=0)return;
    {
        QSignalBlocker a(sampleRate_),b(footerSampleRate_);
        const int i1=sampleRate_?sampleRate_->findData(rate):-1;
        if(i1>=0)sampleRate_->setCurrentIndex(i1);
        const int i2=footerSampleRate_?footerSampleRate_->findData(rate):-1;
        if(i2>=0)footerSampleRate_->setCurrentIndex(i2);
    }
    client_.command({{"cmd","set"},{"sample_rate",rate}},[this,rate](bool ok,const auto &){
        if(!ok)return;
        const QString message=QString("采样率已设为 %1 Hz；正在自动重启后端…").arg(rate);
        report(message);
        requestAutoRestart(message);
    });
}

void MainWindow::refreshOutputFormats() {
    if(!client_.synchronized())return;
    const bool detectRate=autoRateDetectPending_;
    autoRateDetectPending_=false;
    client_.command({{"cmd","output_formats"}},[this,detectRate](bool ok,const auto &reply){
        if(!ok||!outputFormat_){
            detectingOutputFormats_=false;
            updateOutputStateLabels();
            return;
        }
        const QString sink=reply.value("sink").toString();
        const QString currentTarget=lastState_.value("target").toString();
        if(!sink.isEmpty()&&!currentTarget.isEmpty()&&sink!=currentTarget){
            // The output device changed while this query was in flight; do
            // one fresh query instead of painting the old device's values.
            autoRateDetectPending_=autoRateDetectPending_||detectRate;
            QTimer::singleShot(0,this,[this]{if(client_.synchronized()&&!restarting_)refreshOutputFormats();});
            return;
        }
        const QString currentFormat=reply.value("current_format").toString();
        const QString currentRate=reply.value("current_rate").toString();
        QStringList formats;
        for(const auto &value:reply.value("formats").toArray())formats<<value.toString();
        detectedSink_=sink;
        detectedCurrentFormat_=currentFormat;
        detectedCurrentRate_=currentRate;
        detectedFormats_=formats;
        detectedRates_.clear();
        for(const auto &value:reply.value("rates").toArray()){
            const int rate=value.toInt(0);
            if(rate>0&&!detectedRates_.contains(rate))detectedRates_<<rate;
        }
        std::sort(detectedRates_.begin(),detectedRates_.end());
        detectingOutputFormats_=false;
        updateSampleRateOptions();
        QSignalBlocker block(outputFormat_);
        outputFormat_->clear();
        outputFormat_->addItem("自动（设备最高支持）","AUTO");
        for(const auto &format:formats){
            QString label=format;
            if(format=="S16LE")label="16 bit（S16LE）";
            else if(format=="S24LE")label="24 bit（S24LE）";
            else if(format=="S32LE")label="32 bit（S32LE）";
            outputFormat_->addItem(label,format);
        }
        int index=outputFormat_->findData(configuredOutputFormat_);
        if(index<0&&configuredOutputFormat_!="AUTO"){
            outputFormat_->addItem(configuredOutputFormat_+"（当前设备可能不支持）",configuredOutputFormat_);
            index=outputFormat_->findData(configuredOutputFormat_);
        }
        outputFormat_->setCurrentIndex(index>=0?index:0);
        updateOutputStateLabels();
        // A newly selected output device may only support a different clock
        // rate than the saved one (e.g. 48 kHz internal sink after a 384 kHz
        // USB DAC). Re-save the rate the device actually negotiated and let
        // the automatic backend restart bring the engine in line.
        const int rate=currentRate.toInt(0);
        const int configured=lastState_.value("configured_sample_rate").toInt(
            lastState_.value("sample_rate").toInt(0));
        if(detectRate&&rate>0&&isSupportedSampleRate(rate)&&configured>0&&rate!=configured&&
           !restarting_&&!autoRestartPending_){
            const QString message=QString("检测到输出设备当前采样率 %1 Hz，正在切换采样率并重启后端…").arg(rate);
            report(message);
            client_.command({{"cmd","set"},{"sample_rate",rate}},[this,rate,message](bool setok,const auto &){
                if(setok)requestAutoRestart(message);
            });
        }
    });
}

void MainWindow::openDebugConsole() {
    if(!debugDialog_) debugDialog_=new DebugDialog(&client_,this);
    if(!lastState_.isEmpty()) debugDialog_->applyState(lastState_);
    debugDialog_->show();
    debugDialog_->raise();
    debugDialog_->activateWindow();
}
QString MainWindow::autostartFilePath() {
    QString dir=qEnvironmentVariable("V4W_AUTOSTART_DIR");
    if(dir.isEmpty()) dir=QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/autostart";
    return dir+"/v4w-gui.desktop";
}

bool MainWindow::startAtLogin() const {
    return QFileInfo::exists(autostartFilePath());
}

void MainWindow::setStartAtLogin(bool enabled) {
    const QString path=autostartFilePath();
    if(!enabled) {
        QFile::remove(path);
    } else {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate|QIODevice::Text)) {
            report("无法写入自启动项："+path);
        } else {
            // --tray starts the control panel hidden, so logging in does not pop a
            // window over whatever the user is doing.
            const QString entry=QString(
                "[Desktop Entry]\n"
                "Type=Application\n"
                "Name=V4W4L Control Panel\n"
                "Comment=Start the V4W4L control panel in the system tray\n"
                "Exec=%1 --tray\n"
                "Icon=io.github.v4w4l.V4W4L\n"
                "Terminal=false\n"
                "X-GNOME-Autostart-enabled=true\n")
                .arg(execQuoted(QCoreApplication::applicationFilePath()));
            file.write(entry.toUtf8());
            file.close();
            if(!QFileInfo(path).isFile()) report("自启动项创建失败："+path);
        }
    }
    const bool active=startAtLogin();
    if(trayAutostart_&&trayAutostart_->isChecked()!=active) {
        QSignalBlocker block(trayAutostart_); trayAutostart_->setChecked(active);
    }
    if(startAtLoginCheck_&&startAtLoginCheck_->isChecked()!=active) {
        QSignalBlocker block(startAtLoginCheck_); startAtLoginCheck_->setChecked(active);
    }
}

void MainWindow::updateTrayPreferencesUi() {
    const bool available=trayAvailable();
    if(closeToTrayCheck_) {
        closeToTrayCheck_->setEnabled(available);
        closeToTrayCheck_->setToolTip(available
            ?"取消勾选后，关闭窗口就等于退出控制台；v4wd 服务不受影响。"
            :"当前桌面没有可用的系统托盘，关闭窗口会直接退出控制台。");
        if(closeToTrayCheck_->isChecked()!=closeToTray_) {
            QSignalBlocker block(closeToTrayCheck_);
            closeToTrayCheck_->setChecked(closeToTray_);
        }
    }
    if(startAtLoginCheck_) {
        startAtLoginCheck_->setEnabled(available);
        startAtLoginCheck_->setToolTip(available
            ?"写入 "+autostartFilePath()+"，登录后以 --tray 启动，不弹窗。"
            :"当前桌面没有可用的系统托盘，无法以托盘模式自启动。");
        const bool active=startAtLogin();
        if(startAtLoginCheck_->isChecked()!=active) {
            QSignalBlocker block(startAtLoginCheck_);
            startAtLoginCheck_->setChecked(active);
        }
    }
}

void MainWindow::setupTray() {
    if(tray_) return;
    if(!QSystemTrayIcon::isSystemTrayAvailable()) {
        // At cold login an autostarted --tray process can beat plasmashell's
        // StatusNotifierWatcher registration by a few seconds. Retry briefly on
        // real desktops; stay deterministic in offscreen tests.
        if(QGuiApplication::platformName()!="offscreen"&&trayRetryCount_<15) {
            ++trayRetryCount_;
            trayAttachPending_=true;
            trayRetryTimer_.start();
        } else {
            trayAttachPending_=false;
            if(qApp) qApp->setQuitOnLastWindowClosed(true);
            if(!isVisible()&&!quitting_) showFromTray();
        }
        updateTrayPreferencesUi();
        return;
    }
    trayAttachPending_=false;
    trayRetryTimer_.stop();
    setWindowIcon(appIcon());
    tray_=new QSystemTrayIcon(appIcon(),this);
    tray_->setToolTip("V4W4L · 音频控制台");
    auto *menu=new QMenu(this);
    auto *showAction=menu->addAction("显示控制台");
    connect(showAction,&QAction::triggered,this,&MainWindow::toggleWindowVisibility);
    menu->addSeparator();
    trayBypass_=menu->addAction("全局旁路");
    trayBypass_->setCheckable(true);
    connect(trayBypass_,&QAction::triggered,this,[this](bool checked){bypass_->setChecked(checked);});
    auto *reset=menu->addAction("重置全部音效…");
    connect(reset,&QAction::triggered,this,[this]{showFromTray();resetAllEffects(true);});
    auto *about=menu->addAction("关于 V4W4L");
    connect(about,&QAction::triggered,this,[this]{showFromTray();setPage(AboutPage);});
    menu->addSeparator();
    trayAutostart_=menu->addAction("登录时自动启动");
    trayAutostart_->setCheckable(true);
    trayAutostart_->setChecked(startAtLogin());
    connect(trayAutostart_,&QAction::toggled,this,[this](bool checked){setStartAtLogin(checked);});
    trayClose_=menu->addAction("关闭窗口时留在托盘");
    trayClose_->setCheckable(true);
    trayClose_->setChecked(closeToTray_);
    connect(trayClose_,&QAction::toggled,this,[this](bool checked){setCloseToTray(checked);});
    menu->addSeparator();
    auto *quit=menu->addAction("退出");
    connect(quit,&QAction::triggered,this,[this]{quitting_=true;qApp->quit();});
    tray_->setContextMenu(menu);
    connect(tray_,&QSystemTrayIcon::activated,this,[this](QSystemTrayIcon::ActivationReason reason){
        if(reason==QSystemTrayIcon::Trigger||reason==QSystemTrayIcon::DoubleClick) toggleWindowVisibility();
    });
    // Keep the menu's bypass state in sync with the header checkbox.
    connect(bypass_,&QCheckBox::toggled,this,[this](bool checked){
        if(!trayBypass_||trayBypass_->isChecked()==checked)return;
        QSignalBlocker block(trayBypass_);trayBypass_->setChecked(checked);
    });
    tray_->show();
    if(qApp) qApp->setQuitOnLastWindowClosed(false);
    updateTrayPreferencesUi();
}

void MainWindow::setCloseToTray(bool enabled) {
    if(closeToTray_==enabled)return;
    closeToTray_=enabled;
    QSettings().setValue("ui/closeToTray",enabled);
    if(trayClose_) { QSignalBlocker block(trayClose_); trayClose_->setChecked(enabled); }
    if(closeToTrayCheck_&&closeToTrayCheck_->isChecked()!=enabled) {
        QSignalBlocker block(closeToTrayCheck_); closeToTrayCheck_->setChecked(enabled);
    }
}

void MainWindow::showWarningBanner(const QString &text,const QString &tooltip,bool fromOtherDsp) {
    otherDspBannerActive_=fromOtherDsp;
    warningLabel_->setToolTip(tooltip);
    warningLabel_->setText(text);
    warningLabel_->show();
    if(warningDismiss_) warningDismiss_->show();
}

void MainWindow::clearWarningBanner() {
    otherDspBannerActive_=false;
    warningLabel_->clear();
    warningLabel_->hide();
    if(warningDismiss_) warningDismiss_->hide();
}

void MainWindow::showFromTray() {
    if(isMinimized()) showNormal(); else show();
    raise();
    activateWindow();
}

void MainWindow::toggleWindowVisibility() {
    if(isVisible()&&!isMinimized()) hide(); else showFromTray();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if(tray_&&closeToTray_&&!quitting_) {
        // The daemon keeps processing; the window is just a control surface.
        hide();
        event->ignore();
        if(!QSettings().value("ui/trayHintShown",false).toBool()) {
            QSettings().setValue("ui/trayHintShown",true);
            tray_->showMessage("V4W4L 仍在运行","控制台已收起到托盘，音乐处理没有中断。右键托盘图标可以退出。",
                               QSystemTrayIcon::Information,4000);
        }
        return;
    }
    QMainWindow::closeEvent(event);
    // The tray keeps the event loop alive after the last window is gone, so an
    // explicit quit is what makes "close the window" mean "exit" again.
    if(tray_&&!quitting_) QTimer::singleShot(0,qApp,&QCoreApplication::quit);
}

void MainWindow::setPage(int page){
    if(page==SettingsPage&&client_.synchronized())refreshOutputFormats();
    const int row=navigation_->row(navSpacer_);
    const int target=(page==AboutPage&&row>=0)?row+1:(page==AboutPage?navigation_->count()-1:page);
    navigation_->setCurrentRow(target);
    pages_->setCurrentIndex(page);
}
void MainWindow::previewState(const QJsonObject &state){applyState(state);setReady(true);}
QWidget *MainWindow::page(const QString &title,const QString &description) {
    auto *w=new QWidget;auto *v=new QVBoxLayout(w);v->setContentsMargins(14,8,14,18);v->setSpacing(12);v->setAlignment(Qt::AlignTop);
    auto *heading=new QLabel(title);auto f=heading->font();f.setPointSize(f.pointSize()+6);f.setBold(true);heading->setFont(f);v->addWidget(heading);
    auto *sub=new QLabel(description);sub->setWordWrap(true);v->addWidget(sub);return w;
}
QGroupBox *MainWindow::card(QWidget *w,const QString &title) {
    auto *box=new QGroupBox(title);auto *form=new QFormLayout(box);form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);form->setRowWrapPolicy(QFormLayout::WrapLongRows);form->setVerticalSpacing(12);form->setContentsMargins(14,20,14,14);
    box->setMaximumWidth(1000);
    auto *cards=static_cast<AdaptiveCards *>(w->property("adaptiveCards").value<QObject *>());
    if(cards)cards->addCard(box);else static_cast<QVBoxLayout *>(w->layout())->addWidget(box);
    return box;
}
QCheckBox *MainWindow::toggle(QFormLayout *form,const QString &label,const QString &field) {
    auto *c=new QCheckBox(label);c->setObjectName(field);form->addRow(c);
    bindings_.insert(field,{c,[c](auto v){c->setChecked(v.toBool());}});
    // Off effects remain editable for preparation, with an explicit title badge.
    if(field.endsWith("_enabled")) {
        auto *box=qobject_cast<QGroupBox *>(form->parentWidget());
        if(box){const QString title=box->title();
            auto updateBadge=[box,title](bool on){box->setTitle(title+(on?" · 已启用":" · 未启用（可预调）"));};
            updateBadge(false);connect(c,&QCheckBox::toggled,box,updateBadge);
        }
    }
    connect(c,&QCheckBox::toggled,this,[this,field](bool v){edit(field,v);});return c;
}
ParameterControl *MainWindow::parameter(QFormLayout *form,const QString &label,const QString &field,double lo,double hi,double step,double def,const QString &unit,std::function<double(double)> encode,std::function<double(double)> decode) {
    auto *control=new ParameterControl(lo,hi,step,def,unit);control->setObjectName(field);form->addRow(label,control);
    bindings_.insert(field,{control,[control,decode](auto v){if(!control->editing())control->setValue(decode?decode(v.toDouble()):v.toDouble());}});
    control->onChanged=[this,field,encode](double v){edit(field,encode?encode(v):v);};return control;
}
QComboBox *MainWindow::choice(QFormLayout *form,const QString &label,const QString &field,const QStringList &items) {
    auto *c=new QComboBox;c->setObjectName(field);c->addItems(items);form->addRow(label,c);
    bindings_.insert(field,{c,[c](auto v){QSignalBlocker b(c);c->setCurrentIndex(v.toInt());}});
    connect(c,&QComboBox::currentIndexChanged,this,[this,field](int v){edit(field,v);});return c;
}
void MainWindow::edit(const QString &field,const QJsonValue &value) {if(applying_||!ready_)return;++editRevision_;setModified(true);client_.patch(field,value);}
void MainWindow::updateControlAvailability() {
    const bool editable = ready_ && !restarting_;
    for (int page=0; page<pageCount; ++page) {
        // Settings must stay reachable offline (backend restart lives there) and
        // About is read-only, so neither is greyed out while disconnected.
        if (page==SettingsPage || page==AboutPage) continue;
        pages_->widget(page)->setEnabled(editable);
    }
    audioSettings_->setEnabled(editable);
    quantumSettings_->setEnabled(editable);
    if(outputFormatSettings_)outputFormatSettings_->setEnabled(editable);
    if(footerSampleRate_)footerSampleRate_->setEnabled(editable);
    bypass_->setEnabled(editable);
    save_->setEnabled(editable);
    refreshButton_->setEnabled(editable);
    restartButton_->setEnabled(!restarting_ && !client_.pending());
}
void MainWindow::setReady(bool ready) {
    ready_ = ready;
    // Explicit error styling when the backend is unreachable, mirroring the
    // warning banner colour; cleared as soon as a connection is confirmed.
    controlStatus_->setStyleSheet(ready ? QString() :
        QString("QLabel#controlStatus{background:#b3261e;color:#ffffff;border-radius:4px;padding:2px 6px;}"));
    if (!ready) {
        routeStatus_->setText("路由：—");
        targetLabel_->setText("输出设备：—");
        meterStatus_->setText("引擎采样率");
        revisionStatus_->setText("处理状态：—");
        if(envStatus_) envStatus_->setText("未连接");
        if(envTarget_) envTarget_->setText("—");
        if(envEngine_) envEngine_->setText("采样率 — · 处理块 —");
    }
    if (ready && waitingForBackend_)
        finishBackendRestart("后端已重启，控制状态已重新同步。");
    updateControlAvailability();
}
void MainWindow::setModified(bool modified){modified_=modified;modifiedLabel_->setText(modified?"● 已修改":"");}
void MainWindow::report(const QString &text){
    controlStatus_->setText(text);
    if(envStatus_) envStatus_->setText(text);
    controlStatus_->setToolTip(text+"\n控制端同步只表示已读取后端状态，不保证应用音频经过效果链。");
}
void MainWindow::applyState(const QJsonObject &o) {
    lastState_=o;
    applying_=true;
    for(auto it=bindings_.begin();it!=bindings_.end();++it)if(o.contains(it.key()))it.value().apply(o.value(it.key()));
    eq::Gains gains;QString error;if(EqPresetStore::parseGains(o.value("eq_gains").toArray(),gains,error)&&!eq_->editing())eq_->setGains(gains);
    eq_->setActive(o.value("eq_enabled").toBool(),o.value("bypass").toBool());
    if(o.value("sample_rate").toDouble()>0)eq_->setSampleRate(o.value("sample_rate").toDouble());
    if(o.contains("preset_label")){
        const QString label=o.value("preset_label").toString();
        presetName_->setText(label.isEmpty()?"当前音效 · 未命名":"当前音效 · "+label);
    }
    if(o.contains("ir_path")){const QString ir=o.value("ir_path").toString();irPath_->setText(ir);irPath_->setToolTip(ir.isEmpty()?"尚未加载 IR":ir);irPath_->setCursorPosition(ir.size());}
    if(o.contains("quantum")){
        QSignalBlocker b(quantum_),s(scene_);const int q=o.value("quantum").toInt();const auto text=QString::number(q);
        if(quantum_->findText(text)<0)quantum_->addItem(text);quantum_->setCurrentText(text);
        scene_->setCurrentIndex(q==256?0:q==512?1:q==128?2:3);
    }
    const QString target=o.value("target").toString(),description=o.value("target_desc").toString();
    targetDesc_=description.isEmpty()?target:description;
    const bool targetChanged=(!formatsTargetSeen_||target!=lastTargetForFormats_)&&!target.isEmpty();
    if(targetChanged){
        // First sync or device change: drop every old-device value immediately
        // and query the sink instead of leaving its predecessor's rates/formats up.
        detectedSink_.clear();detectedCurrentFormat_.clear();detectedCurrentRate_.clear();detectedFormats_.clear();detectedRates_.clear();
        detectingOutputFormats_=true;
        autoRateDetectPending_=true;
        updateSampleRateOptions();
        if(outputFormat_){
            QSignalBlocker block(outputFormat_);
            outputFormat_->clear();
            outputFormat_->addItem("自动（设备最高支持）","AUTO");
            if(configuredOutputFormat_!="AUTO")
                outputFormat_->addItem(configuredOutputFormat_+"（检测中）",configuredOutputFormat_);
            const int index=outputFormat_->findData(configuredOutputFormat_);
            outputFormat_->setCurrentIndex(index>=0?index:0);
        }
        QTimer::singleShot(0,this,[this]{if(client_.synchronized()&&!restarting_)refreshOutputFormats();});
    }
    if(sampleRate_){
        const int active=o.value("sample_rate").toInt(0);
        const int configured=o.value("configured_sample_rate").toInt(active);
        QSignalBlocker block(sampleRate_);
        const int index=sampleRate_->findData(configured);
        if(index>=0)sampleRate_->setCurrentIndex(index);
    }
    if(outputFormat_){
        configuredOutputFormat_=o.value("output_format").toString("AUTO");
        QSignalBlocker block(outputFormat_);
        int index=outputFormat_->findData(configuredOutputFormat_);
        if(index<0){outputFormat_->addItem(configuredOutputFormat_+"（当前设备可能不支持）",configuredOutputFormat_);index=outputFormat_->findData(configuredOutputFormat_);}
        if(index>=0)outputFormat_->setCurrentIndex(index);
    }
    lastTargetForFormats_=target;
    formatsTargetSeen_=true;
    updateOutputStateLabels();
    if(o.contains("preset_path")) presetPath_=o.value("preset_path").toString();
    targetLabel_->setText("输出设备："+(description.isEmpty()?(target.isEmpty()?QString("—"):target):description));
    targetLabel_->setToolTip(target);
    const auto number=[&o](const QString &k){return o.contains(k)?QString::number(o.value(k).toDouble(),'g',5):QString("—");};
    quantumStatus_->setText(QString("已保存 %1 · 启动 %2 · 当前块 %3 frames%4").arg(number("quantum"),number("active_quantum"),number("process_quantum"),o.contains("quantum")&&o.contains("active_quantum")&&o.value("quantum")!=o.value("active_quantum")?" · 需要重启 v4wd":""));
    const bool linksKnown=o.contains("input_linked")&&o.contains("output_linked");
    routeStatus_->setText(!linksKnown?"路由：—":o.value("input_linked").toBool()&&o.value("output_linked").toBool()?"路由已连接":"路由未完整连接");
    if(envTarget_) envTarget_->setText(description.isEmpty()?(target.isEmpty()?QString("—"):target):description);
    if(envEngine_) envEngine_->setText(QString("采样率 %1 Hz · 处理块 %2 · 已保存 Quantum %3")
        .arg(o.value("sample_rate").toDouble()>0?QString::number(o.value("sample_rate").toInt()):QString("—"))
        .arg(o.contains("process_quantum")?QString::number(o.value("process_quantum").toInt()):QString("—"))
        .arg(o.contains("quantum")?QString::number(o.value("quantum").toInt()):QString("—")));
    routeStatus_->setToolTip(QString("daemon 读到 PipeWire 连线：输入 %1 / 输出 %2。这只表示图中存在连线，程序不会录音回传，因此不能证明扬声器真的在发声。").arg(o.value("input_linked").toBool()?"已连接":"未连接",o.value("output_linked").toBool()?"已连接":"未连接"));
    if(o.contains("debug")) {
        const QJsonObject dbg=o.value("debug").toObject();
        if(dbg.contains("eq_q")&&eq_) eq_->setResponseQ(dbg.value("eq_q").toDouble());
    }
    if(o.contains("sample_rate"))meterSampleRate_=o.value("sample_rate").toDouble();
    if(o.contains("output_ceiling_db"))outputMeter_->setLimitDb(o.value("output_ceiling_db").toDouble());
    outputMeter_->setLimitEnabled(o.value("output_safety_enabled").toBool(true));
    if(auto *reduction=findChild<QLabel *>("limiterReduction")){
        const bool safetyOn=o.value("output_safety_enabled").toBool(true);
        const double applied=std::abs(o.value("limiter_reduction_db").toDouble());
        if(!safetyOn) reduction->setText("已关闭");
        else if(o.contains("limiter_reduction_db")&&applied>0.05)
            reduction->setText(QString("%1 dB（上限 %2 dBFS）")
                .arg(applied,0,'f',1)
                .arg(o.value("output_ceiling_db").toDouble(-1.0),0,'f',1));
        else reduction->setText("未介入");
    }
    // Full state stays at 1 Hz; telemetry refreshes without touching controls.
    if(!meterTelemetrySeen_&&o.contains("input_peak_l")&&o.contains("input_peak_r")&&o.contains("output_peak_l")&&o.contains("output_peak_r")){
        inputMeter_->observe(float(o.value("input_peak_l").toDouble()),float(o.value("input_peak_r").toDouble()));
        outputMeter_->observe(float(o.value("output_peak_l").toDouble()),float(o.value("output_peak_r").toDouble()));
    }
    meterStatus_->setText(meterSampleRate_>0?QString("引擎采样率 %1 Hz").arg(meterSampleRate_,0,'g',6):"引擎采样率 —");
    if(o.contains("control_revision")&&o.contains("applied_revision"))revisionStatus_->setText(o.value("process_quantum").toDouble()<=0?"等待音频处理":o.value("applied_revision").toDouble()>=o.value("control_revision").toDouble()?"音频线程已采用参数":"参数已接受 · 等待音频线程采用");else revisionStatus_->setText("处理状态：—");
    revisionStatus_->setToolTip("仅报告参数快照采用情况，不保证路由或实际扬声器出声。");
    if(o.contains("other_dsp_active")) {
        if(o.value("other_dsp_active").toBool()) {
            const QString sink=o.value("other_dsp_sink").toString("other DSP");
            if(!otherDspWarningDismissed_&&(warningLabel_->isHidden()||otherDspBannerActive_)) {
                showWarningBanner(
                    QString("⚠ 检测到另一个音频处理器正在运行（%1），同时开启可能争夺音频流或导致声音异常；当前输出已尽量避开它，建议只保留一个音效器。").arg(sink),
                    sink,true);
            }
        } else {
            otherDspWarningDismissed_=false;
            if(otherDspBannerActive_) clearWarningBanner();
        }
    }
    if(debugDialog_&&debugDialog_->isVisible()) debugDialog_->applyState(o);
    report("控制端已同步");applying_=false;
}
bool MainWindow::event(QEvent *event) {
    const bool result=QMainWindow::event(event);
    if(event->type()==QEvent::WindowStateChange||event->type()==QEvent::Show||event->type()==QEvent::Hide){
        const bool active=isVisible()&&!isMinimized();
        meterClient_.setActive(active);
        if(active){meterClock_.restart();meterAnimation_.start();}
        else meterAnimation_.stop();
    }
    return result;
}
void MainWindow::updateMeters(){
    const double seconds=meterClock_.restart()/1000.0;
    inputMeter_->advance(seconds);outputMeter_->advance(seconds);
}
QString MainWindow::defaultPresetFileName() const {
    // First save asks for a name: default to the device the sound is playing to.
    QString name=targetDesc_.trimmed();
    if(name.isEmpty())name="v4w-effects";
    name.replace(QRegularExpression(R"([\\/:*?"<>|])"),"_");
    name=name.trimmed();
    if(name.isEmpty())name="v4w-effects";
    return name.left(80);
}

void MainWindow::resetAllEffects(bool ask) {
    if(ask&&QMessageBox::question(this,"重置全部效果",
            "把全部效果参数恢复默认（EQ、音色、动态、空间、卷积、预设名都会清空）。\n"
            "输出设备、Quantum 与安全限幅开关保持不变，磁盘上的预设文件不会被改动。\n\n继续？")
        !=QMessageBox::Yes) return;
    client_.command({{"cmd","reset"}},[this](bool ok,const auto &){
        if(!ok) return;
        presetPath_.clear();
        presetName_->setText("当前音效 · 未命名");
        setModified(false);
        report("已重置全部效果");
    });
}

void MainWindow::saveCurrent() {
    // A real source path decides this, never the displayed label.
    if(!presetPath_.isEmpty()) {
        const bool compatibility=presetPath_.endsWith(".vpf",Qt::CaseInsensitive);
        saveGlobalToPath(presetPath_,compatibility);
        return;
    }
    saveAs();
}

void MainWindow::saveAs() {
    QString path=QFileDialog::getSaveFileName(this,"另存为全局音效",
        QDir::homePath()+"/"+defaultPresetFileName()+".json",
        "V4W4L 音效 (*.json);;ViPER preset (*.vpf)");
    if(path.isEmpty())return;
    const bool compatibility=path.endsWith(".vpf",Qt::CaseInsensitive);
    if(!compatibility&&!path.endsWith(".json",Qt::CaseInsensitive))path+=".json";
    saveGlobalToPath(path,compatibility);
}

void MainWindow::saveGlobal(bool compatibility) {
    QString path=QFileDialog::getSaveFileName(this,compatibility?"导出 VPF 兼容音效":"另存为全局音效",
        QDir::homePath()+"/"+defaultPresetFileName()+(compatibility?".vpf":".json"),
        compatibility?"ViPER preset (*.vpf)":"V4W4L 音效 (*.json)");
    if(path.isEmpty())return;
    const QString suffix=compatibility?".vpf":".json";if(!path.endsWith(suffix,Qt::CaseInsensitive))path+=suffix;
    saveGlobalToPath(path,compatibility);
}
void MainWindow::rememberPreset(const QString &path) {
    QSettings settings("V4W4L","v4w-gui");
    settings.setValue("ui/lastPreset",path);
    // Keep the folder of the file the user actually used in the preset library
    // instead of hard-coding system locations.
    const QString dir=QFileInfo(path).absolutePath();
    auto sources=settings.value("ui/presetSources").toStringList();
    if(!dir.isEmpty()&&!sources.contains(dir)) { sources<<dir; settings.setValue("ui/presetSources",sources); }
}
void MainWindow::saveGlobalToPath(const QString &path,bool compatibility) {
    const auto revision=editRevision_;
    client_.command({{"cmd",compatibility?"save_preset":"save_json"},{"scope","effects"},{"path",path}},
        [this,path,compatibility,revision](bool ok,const auto &reply){
            if(!ok)return;
            // Both writers put the whole current state on disk, so the file the
            // sound came from is now in sync either way. Guard with the revision
            // so edits made while the save was in flight still count.
            presetPath_=path;
            presetName_->setText("当前音效 · "+QFileInfo(path).completeBaseName());
            if(editRevision_==revision)setModified(false);
            rememberPreset(path);
            client_.patch("preset_label",QFileInfo(path).completeBaseName());
            client_.patch("preset_path",path);
            if(!compatibility) {
                report("全局音效保存成功（不含 Quantum）");
            } else if(reply.contains("warning")) {
                // VPF cannot express everything (IR, some fields); the warning
                // banner already explains what was left out.
                report("兼容音效已导出，部分项目无法写入 VPF");
            } else {
                report("兼容音效导出成功");
            }
        });
}
void MainWindow::loadGlobal(const QString &path) {
    if(path.isEmpty())return;
    const auto revision=editRevision_;
    client_.command({{"cmd",path.endsWith(".vpf",Qt::CaseInsensitive)?"load_preset":"load_json"},{"path",path}},[this,path,revision](bool ok,const auto &){if(!ok)return;presetPath_=path;presetName_->setText("当前音效 · "+QFileInfo(path).completeBaseName());rememberPreset(path);client_.patch("preset_label",QFileInfo(path).completeBaseName());client_.patch("preset_path",path);if(editRevision_==revision)setModified(false);});
}
}
