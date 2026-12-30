// SPDX-License-Identifier: GPL-3.0-only
#include "gui/DaemonClient.h"
#include "gui/EqEditor.h"
#include "gui/EqPresetStore.h"
#include "gui/MainWindow.h"
#include "gui/DebugPanel.h"
#include "gui/ParameterControl.h"
#include "core/DebugParams.h"
#include "gui/NavigationDelegate.h"
#include "gui/SingleInstance.h"
#include "gui/StereoMeter.h"
#include <QProxyStyle>
#include <QStyleFactory>
#include <QListWidget>
#include "core/VpfPreset.h"
#include <QtTest>
#include <QPainter>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSlider>
#include <QScrollArea>
#include <QStackedWidget>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QApplication>
#include <QClipboard>
#include <QCheckBox>
#include <QAbstractButton>
#include <QDir>
#include <QGroupBox>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>
#include <QSystemTrayIcon>
#include <cmath>
using namespace v4w::gui;
// Deliberately emulate a theme whose hover decoration paints outside a row.
class OverflowHoverStyle : public QProxyStyle {
public:
    OverflowHoverStyle() : QProxyStyle(QStyleFactory::create("Fusion")) {}
    void drawControl(ControlElement element, const QStyleOption *option,
                     QPainter *painter, const QWidget *widget = nullptr) const override {
        if (element == CE_ItemViewItem && (option->state & State_MouseOver)) {
            painter->fillRect(option->rect.adjusted(0, -12, 0, 12), Qt::red);
            return;
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }
};
class GuiUiTest : public QObject {
    Q_OBJECT
private:
    QTemporaryDir *settingsDir_=nullptr;
    static QJsonObject state() {
        v4w::eq::Gains g;g.fill(1);
        return {{"ok",true},{"pre",1.},{"post",1.},{"pan",0.},{"eq_gains",EqPresetStore::jsonGains(g)},
          {"eq_enabled",true},{"comp_threshold",-20.},{"comp_ratio",4.},{"comp_attack",10.},{"comp_release",100.},
          {"sv_target",-18.},{"sv_max_gain",4.},{"sv_strength",.5},{"bass_spk",60},{"reverb_room",.5},{"reverb_damp",.5},{"reverb_wet",.3},{"reverb_width",.7},{"spatial_width",1.},{"conv_gain",1.},
          {"output_ceiling_db",-1.0},{"output_safety_enabled",true},{"quantum",256},{"active_quantum",256},{"process_quantum",256},{"sample_rate",48000},{"input_peak",.2},{"output_peak",.15},{"input_peak_l",.2},{"input_peak_r",.04},{"output_peak_l",.7},{"output_peak_r",.25},{"input_linked",true},{"output_linked",true},{"target","test.output"},{"target_desc","测试音频设备"},{"control_revision",3},{"applied_revision",3}};
    }
    static QJsonObject formatsReply(const QJsonObject &request) {
        return QJsonObject{{"ok",true},{"request_id",request.value("request_id")},
            {"sink","test.output"},{"current_format","S32LE"},{"current_rate","48000"},
            {"formats",QJsonArray{"S32LE","S24LE","S16LE"}},
            {"rates",QJsonArray{44100,48000,88200,96000,176400,192000,352800,384000}}};
    }
private slots:
    void initTestCase() {
        // Keep every test away from the real user configuration: the GUI
        // writes ui/lastPreset and ui/presetSources through QSettings.
        settingsDir_=new QTemporaryDir;QVERIFY(settingsDir_->isValid());
        QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,settingsDir_->path());
    }
    void cleanupTestCase() {
        QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,
                           QStandardPaths::writableLocation(QStandardPaths::ConfigLocation));
        delete settingsDir_;settingsDir_=nullptr;
    }
    void livePaletteSwitchUpdatesExistingPages() {
        const auto original=qApp->palette();
        struct Restore { QPalette palette; ~Restore(){qApp->setPalette(palette);} } restore{original};
        QVERIFY(qApp->styleSheet().isEmpty());
        MainWindow window(false);window.resize(1024,768);window.previewState(state());window.show();
        const auto widgets=window.findChildren<QWidget *>();
        for(bool dark:{false,true,false,true}) {
            QPalette palette=original;
            const QColor surface=dark?QColor("#20242b"):QColor("#eeeeee");
            const QColor ink=dark?QColor("#edf2f7"):QColor("#15191f");
            for(auto group:{QPalette::Active,QPalette::Inactive,QPalette::Disabled}) {
                palette.setColor(group,QPalette::Window,surface);palette.setColor(group,QPalette::WindowText,ink);
                palette.setColor(group,QPalette::Base,dark?QColor("#151920"):QColor("#ffffff"));
                palette.setColor(group,QPalette::Text,ink);palette.setColor(group,QPalette::Button,surface);
                palette.setColor(group,QPalette::ButtonText,ink);palette.setColor(group,QPalette::Highlight,dark?QColor("#68c9bd"):QColor("#13786c"));
                palette.setColor(group,QPalette::HighlightedText,dark?QColor("#101818"):QColor("#ffffff"));
            }
            qApp->setPalette(palette);QCoreApplication::processEvents();
            for(auto *widget:widgets) {
                // The error banner and the disconnected status label use fixed
                // red/white styling on purpose (KDE-style alerts), so the
                // theme-following invariant does not apply to them.
                const auto name=widget->objectName();
                if(name=="warningBanner"||name=="controlStatus") continue;
                QCOMPARE(widget->palette().color(QPalette::WindowText),ink);
                QCOMPARE(widget->palette().color(QPalette::Window),surface);
                QVERIFY(widget->styleSheet().isEmpty());
            }
            for(int page=0;page<MainWindow::pageCount;++page){window.setPage(page);QCoreApplication::processEvents();QVERIFY(!window.grab().isNull());}
            QComboBox *combo=window.findChild<QComboBox *>("scene");QVERIFY(combo);
            QCOMPARE(combo->view()->palette().color(QPalette::Text),ink);
            const auto path=qEnvironmentVariable("V4W_THEME_SCREENSHOTS");
            if(!path.isEmpty()) {QDir().mkpath(path);window.setPage(1);QCoreApplication::processEvents();QVERIFY(window.grab().save(path+(dark?"/live-dark.png":"/live-light.png")));}
        }
    }
    void stereoMeterPeaksAndHold(){
        StereoMeter meter("输入 · dBFS");meter.observe(1.f,.1f);meter.advance(.033);
        QCOMPARE(meter.level(0),0.0);QVERIFY(std::abs(meter.level(1)+20)<1e-5);
        QCOMPARE(meter.heldPeak(0),0.0);
        for(int i=0;i<20;++i)meter.advance(.033);QCOMPARE(meter.heldPeak(0),0.0);
        for(int i=0;i<30;++i)meter.advance(.033);QVERIFY(meter.heldPeak(0)<0);
        meter.resize(300,77);meter.show();QVERIFY(!meter.grab().isNull());
        QTest::mouseClick(&meter,Qt::LeftButton);QCOMPARE(meter.heldPeak(0),-60.0);
    }
    void meterBallisticsAndBackpressure() {
        MeterBallistics levels;
        levels.observe(1.0f);QCOMPARE(levels.advance(.033),0.0);
        QVERIFY(std::abs(levels.advance(.1)+2.4)<1e-9);
        levels.observe(.5f);levels.observe(.8f);
        const double value=levels.advance(.033);QVERIFY(value>=20*std::log10(.8)-1e-6);
        for(int i=0;i<100;++i)levels.advance(.1);QCOMPARE(levels.value(),-60.0);
        QTemporaryDir dir;QLocalServer server;QVERIFY(server.listen(dir.filePath("meters.sock")));
        MeterClient client;int updates=0;float measured=0;
        client.onPeaks=[&](float input,float){measured=input;++updates;};client.start(server.fullServerName());
        QTRY_VERIFY(server.hasPendingConnections());auto *peer=server.nextPendingConnection();
        QTRY_VERIFY(peer->canReadLine());const auto request=QJsonDocument::fromJson(peer->readLine()).object();
        QCOMPARE(request.value("cmd").toString(),"meters");QTest::qWait(120);
        QVERIFY(!peer->canReadLine()); // No telemetry backlog while a reply is pending.
        peer->write(QJsonDocument(QJsonObject{{"ok",true},{"request_id",request.value("request_id")},{"input_peak",.7},{"output_peak",.3}}).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QTRY_VERIFY(updates>0);QVERIFY(std::abs(measured-.7f)<1e-6);
        client.setActive(false);QTRY_VERIFY(peer->state()==QLocalSocket::UnconnectedState);
    }
    void navigationSpacerTracksResize() {
        MainWindow window(false);window.show();window.setPage(MainWindow::AboutPage);
        auto *nav=window.findChild<QListWidget *>("navigation");QVERIFY(nav);
        const int aboutRow=nav->count()-1;
        for(const QSize size:{QSize(900,600),QSize(1100,760),QSize(1440,900),
                              QSize(960,640),QSize(1600,1000),QSize(1024,700)}) {
            window.resize(size);
            for(int i=0;i<3;++i)QCoreApplication::processEvents();
            const QRect about=nav->visualItemRect(nav->item(aboutRow));
            const QRect viewport=nav->viewport()->rect();
            QVERIFY2(!about.isEmpty(),"About row was not laid out");
            QVERIFY2(qAbs(about.bottom()-viewport.bottom())<=nav->spacing()+2,
                     "About row left the bottom of the sidebar after a resize");
        }
    }
    void navigationSpacerRowPaintsNothing() {
        QListWidget list;
        NavigationDelegate delegate(&list);
        list.setItemDelegate(&delegate);
        list.addItems({"first","second"});
        auto *spacer=new QListWidgetItem;
        spacer->setFlags(Qt::NoItemFlags);
        list.addItem(spacer);
        list.resize(160,200);
        list.show();
        QCoreApplication::processEvents();
        QStyleOptionViewItem option;
        option.initFrom(&list);
        option.widget=&list;
        option.rect=list.visualItemRect(spacer);
        option.state|=QStyle::State_MouseOver;
        QImage image(option.rect.size(),QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        delegate.paint(&painter,option,list.model()->index(2,0));
        painter.end();
        bool painted=false;
        for(int y=0;y<image.height()&&!painted;++y)
            for(int x=0;x<image.width();++x)
                if(qAlpha(image.pixel(x,y))!=0){painted=true;break;}
        QVERIFY2(!painted,"spacer row must not paint a hover band");
    }
    void navigationHoverCannotCoverAdjacentSelection() {
        QListWidget navigation;
        OverflowHoverStyle style;
        navigation.setStyle(&style);
        navigation.addItems({"first", "second", "third"});
        NavigationDelegate delegate;
        QImage image(180,150,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        QPainter painter(&image);
        QStyleOptionViewItem option;
        option.initFrom(&navigation);
        option.widget=&navigation;
        option.rect=QRect(0,50,180,40);
        option.state |= QStyle::State_MouseOver;
        delegate.paint(&painter,option,navigation.model()->index(1,0));
        painter.end();
        QCOMPARE(image.pixelColor(60,55),QColor(Qt::red));
        QCOMPARE(image.pixelColor(60,49),QColor(Qt::white));
        QCOMPARE(image.pixelColor(60,90),QColor(Qt::white));
        MainWindow window(false);window.previewState(state());window.show();
        auto *actual=window.findChild<QListWidget *>("navigation");QVERIFY(actual);
        QVERIFY(dynamic_cast<NavigationDelegate *>(actual->itemDelegate())!=nullptr);
        const auto first=actual->visualItemRect(actual->item(1));
        const auto below=actual->visualItemRect(actual->item(2));
        QVERIFY(first.height()>=actual->fontMetrics().height()+20);
        QVERIFY(!first.intersects(below));
    }
    void aboutPageShowsVersionLicenseAndDiagnostics() {
        MainWindow window(false);window.show();
        auto *navigation=window.findChild<QListWidget *>("navigation");QVERIFY(navigation);
        QVERIFY(MainWindow::pageCount==9);
        // 8 pages + one non-interactive spacer + About, all inside one list so
        // the frame/selection styling is identical for every entry.
        QCOMPARE(navigation->count(),int(MainWindow::AboutPage)+2);
        const int spacerRow=int(MainWindow::AboutPage);
        QCOMPARE(navigation->item(spacerRow)->flags(),Qt::ItemFlags(Qt::NoItemFlags));
        QCOMPARE(navigation->item(spacerRow+1)->text(),QString("关于"));
        window.setPage(MainWindow::AboutPage);
        QCOMPARE(window.pages_->currentIndex(),int(MainWindow::AboutPage));
        QCOMPARE(navigation->currentRow(),spacerRow+1);
        window.setPage(MainWindow::PresetPage);
        QCOMPARE(window.pages_->currentIndex(),int(MainWindow::PresetPage));
        QCOMPARE(navigation->currentRow(),int(MainWindow::PresetPage));
        window.setPage(MainWindow::AboutPage);
        // The About row is pushed to the bottom of the viewport by the spacer.
        QCoreApplication::processEvents();
        const QRect about=navigation->visualItemRect(navigation->item(spacerRow+1));
        const QRect viewport=navigation->viewport()->rect();
        QVERIFY(about.isValid()&&viewport.isValid());
        QVERIFY(qAbs(about.bottom()-viewport.bottom())<=navigation->spacing()+2);
        // Settings stays reachable and About stays readable while offline.
        QVERIFY(!window.ready_);
        QVERIFY(window.pages_->widget(MainWindow::SettingsPage)->isEnabled());
        QVERIFY(window.pages_->widget(MainWindow::AboutPage)->isEnabled());
        QVERIFY(!window.pages_->widget(MainWindow::PresetPage)->isEnabled());
        auto *version=window.findChild<QLabel *>("aboutVersion");QVERIFY(version);
        QVERIFY(version->text().contains("1.0.0"));
        auto *license=window.findChild<QLabel *>("aboutLicense");QVERIFY(license);
        QVERIFY(license->text().contains("GPL-3.0-only"));
        auto *backend=window.findChild<QLabel *>("aboutBackendStatus");QVERIFY(backend);
        QCOMPARE(backend->text(),QString("未连接"));
        window.previewState(state());
        QVERIFY(backend->text().contains("已同步")||backend->text().contains("控制端"));
        auto *target=window.findChild<QLabel *>("aboutTarget");QVERIFY(target);
        QVERIFY(target->text().contains("测试音频设备"));
        QVERIFY(!target->text().startsWith("输出设备：输出设备"));
        auto *engine=window.findChild<QLabel *>("aboutEngine");QVERIFY(engine);
        QVERIFY(engine->text().contains("48000"));
        auto *copy=window.findChild<QPushButton *>("aboutDiagnostics");QVERIFY(copy);
        copy->click();
        const QString clipboard=QApplication::clipboard()->text();
        QVERIFY(clipboard.contains("V4W4L"));
        QVERIFY(clipboard.contains("测试音频设备"));
        QVERIFY(!window.grab().isNull());
    }
    void backendRestartControlsAvailableOffline() {
        MainWindow window(false);window.setPage(MainWindow::SettingsPage);window.show();
        auto *button=window.findChild<QAbstractButton *>("restartBackend");
        auto *status=window.findChild<QLabel *>("backendRestartStatus");
        QVERIFY(button&&status);QVERIFY(button->isEnabled());
        QVERIFY(!window.findChild<QCheckBox *>("swap_channels")->isEnabled());
        window.restarting_=true;window.updateControlAvailability();QVERIFY(!button->isEnabled());
        window.waitingForBackend_=true;
        window.previewState(state());
        QVERIFY(button->isEnabled());QVERIFY(status->text().contains("重新同步"));
        QVERIFY(window.findChild<QCheckBox *>("swap_channels")->isEnabled());
    }
    void backendRestartWaitsForFreshConnection() {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        QFile command(dir.filePath("systemctl"));QVERIFY(command.open(QIODevice::WriteOnly));
        command.write("#!/bin/sh\n[ \"$#\" -eq 3 ] && [ \"$1\" = --user ] && [ \"$2\" = restart ] && [ \"$3\" = v4w.service ] || exit 42\n");
        command.close();QVERIFY(command.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner));
        struct RestorePath { QByteArray value; ~RestorePath(){qputenv("PATH",value);} } restore{qgetenv("PATH")};
        qputenv("PATH",dir.path().toUtf8()+':'+restore.value);
        QLocalServer server;QVERIFY(server.listen(dir.filePath("restart.sock")));
        MainWindow window(false);window.client_.start(server.fullServerName());
        QTRY_VERIFY(server.hasPendingConnections());auto *peer=server.nextPendingConnection();
        QTRY_VERIFY(peer->canReadLine());
        auto respond=[&](QLocalSocket *socket){
            const auto request=QJsonDocument::fromJson(socket->readLine()).object();
            QCOMPARE(request.value("cmd").toString(),"get");
            auto reply=state();reply.insert("request_id",request.value("request_id"));
            socket->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');socket->flush();
        };
        respond(peer);QTRY_VERIFY(window.ready_);
        QTRY_VERIFY(peer->canReadLine());
        const auto formats=QJsonDocument::fromJson(peer->readLine()).object();
        QCOMPARE(formats.value("cmd").toString(),QString("output_formats"));
        peer->write(QJsonDocument(formatsReply(formats)).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QCoreApplication::processEvents();
        window.findChild<QAbstractButton *>("restartBackend")->click();
        QTRY_VERIFY(server.hasPendingConnections());auto *replacement=server.nextPendingConnection();
        QTRY_VERIFY(replacement->canReadLine());
        QVERIFY(window.waitingForBackend_&&!window.ready_);
        QVERIFY(!window.restartStatus_->text().contains("后端已重启"));
        respond(replacement);QTRY_VERIFY(window.ready_&&!window.restarting_);
        QVERIFY(window.restartStatus_->text().contains("后端已重启"));
    }
    void trayAndAutostartPreferences() {
        // Offscreen QPA has no system tray: the controls exist but stay
        // disabled, and the window must still behave like a plain window.
        MainWindow window(false);
        QVERIFY(!window.trayAvailable());
        auto *toTray=window.findChild<QCheckBox *>("closeToTray");
        auto *autostart=window.findChild<QCheckBox *>("startAtLogin");
        QVERIFY(toTray&&autostart);
        QVERIFY(!toTray->isEnabled());
        QVERIFY(!autostart->isEnabled());
        // Closing to tray is on by default, but without a tray the pref must
        // not swallow the close.
        QVERIFY(window.closeToTray());

        QTemporaryDir autostartDir;
        QVERIFY(autostartDir.isValid());
        qputenv("V4W_AUTOSTART_DIR",autostartDir.path().toUtf8());
        const QString path=MainWindow::autostartFilePath();
        QCOMPARE(path,autostartDir.path()+"/v4w-gui.desktop");
        QVERIFY(!window.startAtLogin());
        window.setStartAtLogin(true);
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(window.startAtLogin());
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly|QIODevice::Text));
        const QString entry=QString::fromUtf8(file.readAll());
        file.close();
        QVERIFY(entry.contains("Type=Application"));
        QVERIFY(entry.contains("--tray"));
        QVERIFY(entry.contains("Icon=io.github.v4w4l.V4W4L"));
        QVERIFY(entry.contains("X-GNOME-Autostart-enabled=true"));
        window.setStartAtLogin(false);
        QVERIFY(!QFileInfo::exists(path));
        qunsetenv("V4W_AUTOSTART_DIR");

        // The close-to-tray choice survives a restart.
        window.setCloseToTray(false);
        QCOMPARE(QSettings().value("ui/closeToTray").toBool(),false);
        { MainWindow reopened(false); QVERIFY(!reopened.closeToTray()); }
        window.setCloseToTray(true);
        { MainWindow reopened(false); QVERIFY(reopened.closeToTray()); }

        // Regression: makeSettingsPage() runs before setupTray(); when a tray
        // icon attaches later, updateTrayPreferencesUi() must enable both
        // checkboxes instead of leaving them permanently greyed out.
        QSystemTrayIcon fakeTray;
        window.tray_=&fakeTray;
        window.updateTrayPreferencesUi();
        QVERIFY(toTray->isEnabled());
        QVERIFY(autostart->isEnabled());
        window.tray_=nullptr;
        window.updateTrayPreferencesUi();
        QVERIFY(!toTray->isEnabled());
        QVERIFY(!autostart->isEnabled());
    }
    void initialSyncGateAndPages() {
        MainWindow window(false);QVERIFY(!window.findChild<QCheckBox *>("bypass")->isEnabled());
        window.previewState(state());QVERIFY(window.findChild<QCheckBox *>("bypass")->isEnabled());
        auto *route=window.findChild<QLabel *>("routeStatus");
        QVERIFY(route->text().contains("路由已连接"));
        QVERIFY(route->toolTip().contains("不能证明扬声器真的在发声"));
        for(const auto size:{QSize(900,600),QSize(1024,768)}) {
            window.resize(size);window.show();
            for(int page=0;page<MainWindow::pageCount;++page) {
                window.setPage(page);QCoreApplication::processEvents();QCOMPARE(window.size(),size);QVERIFY(!window.grab().isNull());
                for(auto *scroll:window.findChildren<QScrollArea *>())if(scroll->isVisible()) {
                    QCOMPARE(scroll->horizontalScrollBar()->maximum(),0);
                    for(auto *button:scroll->findChildren<QAbstractButton *>())if(button->isVisible()) {
                        const auto bounds=QRect(button->mapTo(scroll->widget(),QPoint()),button->size());
                        QVERIFY2(bounds.left()>=0&&bounds.right()<scroll->widget()->width(),qPrintable(button->text()));
                    }
                }
            }
        }
    }
    void eqEditingUndoAndClamp() {
        EqEditor editor;editor.resize(720,400);editor.show();auto *plot=editor.findChild<QWidget *>("eqPlot");plot->setFocus();
        const int band=editor.selectedBand();QTest::keyClick(plot,Qt::Key_Up);QVERIFY(std::abs(20*std::log10(editor.gains()[band])-1)<.001);
        editor.undo();QCOMPARE(editor.gains()[band],1.f);editor.redo();QVERIFY(editor.gains()[band]>1);
        auto g=editor.gains();g[band]=0;editor.setGains(g);QCOMPARE(editor.gains()[band],0.f);
        QVERIFY(std::isfinite(v4w::eq::response_db(1000.,editor.gains())));
        QCOMPARE(v4w::eq::effective_gain_db(0),-60.);
        editor.saveComparisonPoint();const auto a=editor.gains();auto b=a;b[3]=1.5;editor.applyUserGains(b);editor.compareA();QCOMPARE(editor.gains(),a);editor.compareB();QCOMPARE(editor.gains(),b);editor.undo();QCOMPARE(editor.gains(),a);
        const auto before=editor.gains();QTest::mouseDClick(plot,Qt::LeftButton,Qt::NoModifier,QPoint(100,10));QCOMPARE(editor.gains(),before);
        // Exercise the primary mouse path as well as keyboard editing.
        v4w::eq::Gains flat;flat.fill(1);editor.setGains(flat);QCoreApplication::processEvents();
        const QRectF graph=QRectF(plot->rect()).adjusted(48,20,-16,-30);
        const QPoint anchor(int(std::lround(graph.left()+std::log(1000./20.)/std::log(1000.)*graph.width())),int(std::lround(graph.bottom()-24./42.*graph.height())));
        QTest::mouseClick(plot,Qt::LeftButton,Qt::NoModifier,anchor+QPoint(0,-45));QCOMPARE(editor.gains(),flat);
        QTest::mousePress(plot,Qt::LeftButton,Qt::NoModifier,anchor);QCOMPARE(editor.gains(),flat);
        QTest::mouseMove(plot,anchor+QPoint(0,-15));QTest::mouseRelease(plot,Qt::LeftButton,Qt::NoModifier,anchor+QPoint(0,-15));
        QVERIFY(editor.gains()[8]>1);editor.undo();QCOMPARE(editor.gains(),flat);
    }
    void eqOnlyPresetRoundtrip() {
        QTemporaryDir temp;QVERIFY(temp.isValid());v4w::eq::Gains gains;gains.fill(1);gains[0]=0;gains[9]=1.3f;QString error;
        const auto json=temp.filePath("eq.json");QVERIFY2(EqPresetStore::save(json,gains,error),qPrintable(error));v4w::eq::Gains loaded;
        QVERIFY2(EqPresetStore::read(json,loaded,error),qPrintable(error));QCOMPARE(loaded,gains);
        v4w::VpfPreset preset;preset.eq_enabled=false;preset.eq_gain=gains;preset.pre=.3f;preset.bass_enabled=true;
        const auto vpf=temp.filePath("disabled.vpf");QVERIFY(v4w::save_vpf_freestyle(vpf.toStdString(),preset));
        QVERIFY2(EqPresetStore::read(vpf,loaded,error),qPrintable(error));QCOMPARE(loaded,gains);
        QFile invalid(temp.filePath("bad.json"));QVERIFY(invalid.open(QIODevice::WriteOnly));invalid.write("{\"format\":\"v4w4l-eq-preset\",\"version\":1,\"eq_gains\":[1,2]}");invalid.close();
        QVERIFY(!EqPresetStore::read(invalid.fileName(),loaded,error));
    }
    void serialQueueConfirmationAndDisconnect() {
        QTemporaryDir dir;QLocalServer server;QVERIFY(server.listen(dir.filePath("test.sock")));
        DaemonClient client;bool ready=false;int states=0;QJsonObject displayed;client.onReady=[&](bool v){ready=v;};client.onState=[&](auto o){displayed=o;++states;};
        client.start(server.fullServerName());QTRY_VERIFY(server.hasPendingConnections());auto *peer=server.nextPendingConnection();
        auto request=[&](){QJsonObject result;if(peer->canReadLine())result=QJsonDocument::fromJson(peer->readLine()).object();return result;};
        QTRY_VERIFY(peer->canReadLine());const auto first=request();QCOMPARE(first.value("cmd").toString(),"get");QVERIFY(!ready);
        auto reply=state();reply.insert("request_id","wrong-id");peer->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');peer->flush();QTest::qWait(5);QVERIFY(!ready);
        reply.insert("request_id",first.value("request_id"));peer->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');peer->flush();QTRY_VERIFY(ready);
        client.patch("pan",.4);QTRY_VERIFY(peer->canReadLine());auto patch=request();QCOMPARE(patch.value("cmd").toString(),"set");QCOMPARE(patch.value("pan").toDouble(),.4);QVERIFY(!patch.contains("pre"));
        client.patch("pan",.8);
        peer->write(QJsonDocument(QJsonObject{{"ok",true},{"request_id",patch.value("request_id")}}).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QTRY_VERIFY(peer->canReadLine());auto confirm=request();QCOMPARE(confirm.value("cmd").toString(),"get");
        reply=state();reply.insert("pan",.4);reply.insert("request_id",confirm.value("request_id"));peer->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QTRY_VERIFY(states>=2);QCOMPARE(displayed.value("pan").toDouble(),.8);
        QTRY_VERIFY(peer->canReadLine());auto second=request();QCOMPARE(second.value("pan").toDouble(),.8);
        peer->write(QJsonDocument(QJsonObject{{"ok",false},{"error","invalid pan"},{"request_id",second.value("request_id")}}).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QTRY_VERIFY(peer->canReadLine());const auto rollback=request();QCOMPARE(rollback.value("cmd").toString(),"get");
        reply=state();reply.insert("pan",.4);reply.insert("request_id",rollback.value("request_id"));peer->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');peer->flush();QTRY_COMPARE(displayed.value("pan").toDouble(),.4);
        client.patch("pan",.9);peer->disconnectFromServer();QTRY_VERIFY(!ready);QVERIFY(!client.pending());
    }
    void saveUsesRealSourcePathNeverTheLabel() {
        // The overwrite decision must come from a recorded source path, never
        // from the displayed name.
        MainWindow labelled(false);
        auto onlyLabel=state();
        onlyLabel.insert("preset_label","example preset");
        labelled.previewState(onlyLabel);
        QVERIFY(labelled.presetPath_.isEmpty());

        MainWindow stored(false);
        auto withPath=state();
        withPath.insert("preset_label","example preset");
        withPath.insert("preset_path","/tmp/some where/example preset.json");
        stored.previewState(withPath);
        QCOMPARE(stored.presetPath_,QString("/tmp/some where/example preset.json"));

        // Loading a preset records its path; saving then overwrites that file.
        QTemporaryDir dir;QVERIFY(dir.isValid());
        const QString source=dir.filePath("source preset.json");
        {QFile file(source);QVERIFY(file.open(QIODevice::WriteOnly));
         file.write("{\"format\":\"v4w4l-preset\",\"version\":2,\"scope\":\"effects\"}");file.close();}
        MainWindow loaded(false);
        loaded.presetPath_=source;
        QCOMPARE(loaded.presetPath_,source);

        // First save / Save As default to the current output device name.
        MainWindow named(false);
        named.previewState(state());
        QCOMPARE(named.defaultPresetFileName(),QString("测试音频设备"));
    }
    void presetLibraryListsConfiguredSources() {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        const QString presets=dir.filePath("presets");QVERIFY(QDir().mkpath(presets));
        QFile file(presets+"/demo preset.json");QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"format\":\"v4w4l-preset\",\"version\":2,\"scope\":\"effects\"}");file.close();
        QSettings original("V4W4L","v4w-gui");
        QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,dir.path());
        {QSettings settings("V4W4L","v4w-gui");settings.clear();settings.setValue("ui/presetSources",QStringList{presets});}
        {MainWindow window(false);auto *list=window.findChild<QListWidget *>("globalPresetList");QVERIFY(list);
         QCOMPARE(list->count(),1);QVERIFY(list->item(0)->text().contains("demo preset"));
         QCOMPARE(list->item(0)->data(Qt::UserRole).toString(),presets+"/demo preset.json");}
    }
    void safetySwitchAndPresetLabelReflectState() {
        MainWindow window(false);
        auto off=state();
        off.insert("output_safety_enabled",false);
        off.insert("limiter_reduction_db",3.2);
        off.insert("preset_label","example preset");
        window.previewState(off);
        auto *reduction=window.findChild<QLabel *>("limiterReduction");
        QVERIFY(reduction);QCOMPARE(reduction->text(),QString("已关闭"));
        QVERIFY(window.findChild<QLabel *>("presetName")->text().contains("example preset"));
        auto *ceiling=dynamic_cast<ParameterControl *>(window.findChild<QWidget *>("output_ceiling_db"));
        QVERIFY(ceiling);QVERIFY(!ceiling->isEnabled());
        auto on=state();
        on.insert("output_safety_enabled",true);
        on.insert("limiter_reduction_db",0.0);
        window.previewState(on);
        QCOMPARE(reduction->text(),QString("未介入"));
        QVERIFY(ceiling->isEnabled());
        auto active=state();
        active.insert("output_safety_enabled",true);
        active.insert("limiter_reduction_db",-1.4);
        window.previewState(active);
        QVERIFY(reduction->text().contains("1.4"));
    }
    void presetLibraryHiddenEntriesAndDoubleClickLoad() {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        const QString presets=dir.filePath("presets");QVERIFY(QDir().mkpath(presets));
        for(const auto &name:{"alpha","beta"}) {
            QFile file(presets+"/"+QString(name)+".json");QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("{\"format\":\"v4w4l-preset\",\"version\":2,\"scope\":\"effects\",\"pre\":1.0}");file.close();
        }
        QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,dir.path());
        {QSettings settings("V4W4L","v4w-gui");settings.clear();
         settings.setValue("ui/presetSources",QStringList{presets});
         settings.setValue("ui/presetHidden",QStringList{presets+"/alpha.json"});}
        QLocalServer server;QVERIFY(server.listen(dir.filePath("presets.sock")));
        MainWindow window(false);window.client_.start(server.fullServerName());
        QTRY_VERIFY(server.hasPendingConnections());auto *peer=server.nextPendingConnection();
        QTRY_VERIFY(peer->canReadLine());
        const auto initial=QJsonDocument::fromJson(peer->readLine()).object();
        auto reply=state();reply.insert("request_id",initial.value("request_id"));
        peer->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QTRY_VERIFY(window.ready_);
        QTRY_VERIFY(peer->canReadLine());
        const auto formats=QJsonDocument::fromJson(peer->readLine()).object();
        QCOMPARE(formats.value("cmd").toString(),QString("output_formats"));
        peer->write(QJsonDocument(formatsReply(formats)).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        auto *list=window.findChild<QListWidget *>("globalPresetList");QVERIFY(list);
        QCOMPARE(list->count(),1);
        QVERIFY(list->item(0)->text().contains("beta"));
        // Double-clicking an entry must issue a load command for that file.
        QVERIFY(QMetaObject::invokeMethod(list,"itemDoubleClicked",Qt::DirectConnection,
                                          Q_ARG(QListWidgetItem *,list->item(0))));
        QTRY_VERIFY(peer->canReadLine());
        const auto command=QJsonDocument::fromJson(peer->readLine()).object();
        QCOMPARE(command.value("cmd").toString(),"load_json");
        QCOMPARE(command.value("path").toString(),presets+"/beta.json");
    }
    void resetAllEffectsSendsCommandAndClearsPreset() {
        QTemporaryDir dir;QLocalServer server;QVERIFY(server.listen(dir.filePath("reset.sock")));
        MainWindow window(false);window.client_.start(server.fullServerName());
        QTRY_VERIFY(server.hasPendingConnections());auto *peer=server.nextPendingConnection();
        QTRY_VERIFY(peer->canReadLine());
        const auto initial=QJsonDocument::fromJson(peer->readLine()).object();
        auto reply=state();reply.insert("request_id",initial.value("request_id"));
        peer->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QTRY_VERIFY(window.ready_);
        QTRY_VERIFY(peer->canReadLine());
        const auto formats=QJsonDocument::fromJson(peer->readLine()).object();
        QCOMPARE(formats.value("cmd").toString(),QString("output_formats"));
        peer->write(QJsonDocument(formatsReply(formats)).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QCoreApplication::processEvents();
        window.presetPath_="/tmp/keep.json";
        window.resetAllEffects(false);
        QTRY_VERIFY(peer->canReadLine());
        const auto command=QJsonDocument::fromJson(peer->readLine()).object();
        QCOMPARE(command.value("cmd").toString(),"reset");
        peer->write(QJsonDocument(QJsonObject{{"ok",true},{"request_id",command.value("request_id")}})
                        .toJson(QJsonDocument::Compact)+'\n');
        peer->flush();QCoreApplication::processEvents();
        QVERIFY(window.presetPath_.isEmpty());
        QVERIFY(window.findChild<QLabel *>("presetName")->text().contains("未命名"));
        // The daemon's follow-up get carries empty identity: the label must stay clean.
        window.previewState(state());
        QVERIFY(window.findChild<QLabel *>("presetName")->text().contains("未命名"));
    }
    void saveCompletionPreservesLaterEdits() {
        QTemporaryDir dir;QLocalServer server;QVERIFY(server.listen(dir.filePath("save.sock")));MainWindow window(false);
        window.client_.start(server.fullServerName());QTRY_VERIFY(server.hasPendingConnections());auto *peer=server.nextPendingConnection();
        QTRY_VERIFY(peer->canReadLine());auto initial=QJsonDocument::fromJson(peer->readLine()).object();auto reply=state();reply.insert("request_id",initial.value("request_id"));peer->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');peer->flush();QTRY_VERIFY(window.ready_);
        QTRY_VERIFY(peer->canReadLine());auto formats=QJsonDocument::fromJson(peer->readLine()).object();QCOMPARE(formats.value("cmd").toString(),QString("output_formats"));
        peer->write(QJsonDocument(formatsReply(formats)).toJson(QJsonDocument::Compact)+'\n');peer->flush();QCoreApplication::processEvents();
        window.setModified(true);window.saveGlobalToPath(dir.filePath("effects.json"),false);
        QTRY_VERIFY(peer->canReadLine());auto save=QJsonDocument::fromJson(peer->readLine()).object();QCOMPARE(save.value("cmd").toString(),"save_json");QCOMPARE(save.value("scope").toString(),"effects");
        window.edit("pan",.2);
        peer->write(QJsonDocument(QJsonObject{{"ok",true},{"request_id",save.value("request_id")}}).toJson(QJsonDocument::Compact)+'\n');peer->flush();QCoreApplication::processEvents();QVERIFY(window.modified_);
    }
    void vpfSaveClearsModifiedState() {
        // Regression: exporting to .vpf reported success but left "已修改" on,
        // because only the JSON branch reset the marker.
        QTemporaryDir dir;QLocalServer server;QVERIFY(server.listen(dir.filePath("vpf.sock")));MainWindow window(false);
        window.client_.start(server.fullServerName());QTRY_VERIFY(server.hasPendingConnections());auto *peer=server.nextPendingConnection();
        QTRY_VERIFY(peer->canReadLine());auto initial=QJsonDocument::fromJson(peer->readLine()).object();auto reply=state();reply.insert("request_id",initial.value("request_id"));peer->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n');peer->flush();QTRY_VERIFY(window.ready_);
        QTRY_VERIFY(peer->canReadLine());auto formats=QJsonDocument::fromJson(peer->readLine()).object();QCOMPARE(formats.value("cmd").toString(),QString("output_formats"));
        peer->write(QJsonDocument(formatsReply(formats)).toJson(QJsonDocument::Compact)+'\n');peer->flush();QCoreApplication::processEvents();
        window.setModified(true);
        const QString target=dir.filePath("compat preset.vpf");
        window.saveGlobalToPath(target,true);
        QTRY_VERIFY(peer->canReadLine());auto save=QJsonDocument::fromJson(peer->readLine()).object();
        QCOMPARE(save.value("cmd").toString(),"save_preset");
        QCOMPARE(save.value("scope").toString(),"effects");
        QCOMPARE(save.value("path").toString(),target);
        peer->write(QJsonDocument(QJsonObject{{"ok",true},{"request_id",save.value("request_id")}}).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        QTRY_VERIFY(!window.modified_);
        QCOMPARE(window.presetPath_,target);
        QVERIFY(window.findChild<QLabel *>("presetName")->text().contains("compat preset"));
    }
    void singleInstanceHandoff() {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        const QString sock=dir.filePath("gui.sock");
        SingleInstance primary;
        bool activated=false;
        primary.onActivateRequested=[&]{activated=true;};
        QVERIFY(primary.acquireOrActivate(sock,true));

        SingleInstance hiddenSecond;
        QVERIFY(!hiddenSecond.acquireOrActivate(sock,false));
        QCoreApplication::processEvents();
        QVERIFY(!activated);

        SingleInstance shownSecond;
        QVERIFY(!shownSecond.acquireOrActivate(sock,true));
        QTRY_VERIFY(activated);

        bool debugRequested = false;
        primary.onDebugRequested = [&]{ debugRequested = true; };
        SingleInstance debugSecond;
        QVERIFY(!debugSecond.acquireOrActivate(sock, true, 600, true));
        QTRY_VERIFY(debugRequested);
    }
    void otherDspWarningBannerLifecycle() {
        MainWindow window(false);
        auto *banner=window.findChild<QLabel *>("warningBanner");
        auto *dismiss=window.findChild<QPushButton *>("dismissWarning");
        QVERIFY(banner&&dismiss);
        QVERIFY(banner->isHidden());

        auto withDsp=state();
        withDsp.insert("other_dsp_active",true);
        withDsp.insert("other_dsp_sink","jamesdsp_sink");
        window.previewState(withDsp);
        QVERIFY(!banner->isHidden());
        QVERIFY(banner->text().contains("jamesdsp_sink"));

        // Dismissing keeps it quiet across subsequent 1 Hz polls while the
        // other DSP stays active, until it disappears and comes back later.
        dismiss->click();
        QVERIFY(banner->isHidden());
        window.previewState(withDsp);
        QVERIFY(banner->isHidden());

        auto withoutDsp=state();
        withoutDsp.insert("other_dsp_active",false);
        withoutDsp.insert("other_dsp_sink","");
        window.previewState(withoutDsp);
        window.previewState(withDsp);
        QVERIFY(!banner->isHidden());

        window.previewState(withoutDsp);
        QVERIFY(banner->isHidden());
    }
    void outputSettingsReflectState() {
        MainWindow window(false);
        auto *rate=window.findChild<QComboBox *>("sampleRate");
        auto *format=window.findChild<QComboBox *>("outputFormat");
        auto *footerRate=window.findChild<QComboBox *>("footerSampleRate");
        auto *row=window.findChild<QWidget *>("outputSettingsRow");
        QVERIFY(rate&&format&&footerRate&&row);
        QCOMPARE(rate->count(),8);
        QCOMPARE(footerRate->count(),8);
        QCOMPARE(format->currentData().toString(),QString("AUTO"));
        auto s=state();
        s.insert("sample_rate",48000);
        s.insert("configured_sample_rate",96000);
        s.insert("output_format","S24LE");
        window.previewState(s);
        QCOMPARE(rate->currentData().toInt(),96000);
        QCOMPARE(footerRate->currentData().toInt(),96000);
        auto *rateStatus=window.findChild<QLabel *>("sampleRateStatus");
        QVERIFY(rateStatus);
        QVERIFY(rateStatus->text().contains("已保存 96000 Hz")&&rateStatus->text().contains("需重启后端生效"));
        QCOMPARE(format->currentData().toString(),QString("S24LE"));
        window.show();QCoreApplication::processEvents();
        const int rateY=rate->mapTo(&window,QPoint(0,0)).y();
        const int formatY=format->mapTo(&window,QPoint(0,0)).y();
        QVERIFY2(std::abs(rateY-formatY)<=4,"sample rate and format controls are not on the same row");
    }
    void deviceChangeRefreshesFormatsAndAutoRestarts() {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        const QString marker=dir.filePath("restarts");
        QFile command(dir.filePath("systemctl"));QVERIFY(command.open(QIODevice::WriteOnly));
        command.write(QString("#!/bin/sh\n"
            "[ \"$#\" -eq 3 ] && [ \"$1\" = --user ] && [ \"$2\" = restart ] && [ \"$3\" = v4w.service ] || exit 42\n"
            "printf 'restarted\\n' >> '%1'\n").arg(marker).toUtf8());
        command.close();QVERIFY(command.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner));
        struct RestorePath { QByteArray value; ~RestorePath(){qputenv("PATH",value);} } restore{qgetenv("PATH")};
        qputenv("PATH",dir.path().toUtf8()+':'+restore.value);
        QLocalServer server;QVERIFY(server.listen(dir.filePath("auto.sock")));
        MainWindow window(false);window.client_.start(server.fullServerName());
        auto readLine=[&](QLocalSocket *peer)->QJsonObject {
            QElapsedTimer timer;timer.start();
            while(!peer->canReadLine()&&timer.elapsed()<8000){QCoreApplication::processEvents();QTest::qWait(2);}
            if(!peer->canReadLine())return {};
            return QJsonDocument::fromJson(peer->readLine()).object();
        };
        auto replyJson=[&](QLocalSocket *peer,const QJsonObject &object){
            peer->write(QJsonDocument(object).toJson(QJsonDocument::Compact)+'\n');peer->flush();
        };
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(),8000);
        auto *peer=server.nextPendingConnection();
        auto initial=readLine(peer);QVERIFY(!initial.isEmpty());
        QCOMPARE(initial.value("cmd").toString(),QString("get"));
        auto oldState=state();
        oldState.insert("sample_rate",384000);oldState.insert("configured_sample_rate",384000);
        oldState.insert("target","old.output");oldState.insert("target_desc","旧设备");
        auto reply=oldState;reply.insert("request_id",initial.value("request_id"));
        replyJson(peer,reply);
        QTRY_VERIFY(window.ready_);
        auto initialFormats=readLine(peer);QVERIFY(!initialFormats.isEmpty());
        QCOMPARE(initialFormats.value("cmd").toString(),QString("output_formats"));
        replyJson(peer,QJsonObject{{"ok",true},{"request_id",initialFormats.value("request_id")},
            {"sink","old.output"},{"current_format","S32LE"},{"current_rate","384000"},
            {"formats",QJsonArray{"S32LE","S24LE","S16LE"}},
            {"rates",QJsonArray{44100,48000,88200,96000,176400,192000,352800,384000}}});
        QCoreApplication::processEvents();
        // Simulate the daemon reporting a new output device (48 kHz internal
        // sink) while the engine was saved at 384 kHz.
        auto newState=oldState;
        newState.insert("target","new.output");newState.insert("target_desc","新设备");
        window.previewState(newState);
        auto formatsReq=readLine(peer);QVERIFY(!formatsReq.isEmpty());
        QCOMPARE(formatsReq.value("cmd").toString(),QString("output_formats"));
        replyJson(peer,QJsonObject{{"ok",true},{"request_id",formatsReq.value("request_id")},
            {"sink","new.output"},{"current_format","S32LE"},{"current_rate","48000"},
            {"formats",QJsonArray{"S32LE"}},{"rates",QJsonArray{48000}}});
        // The new device is detected at 48 kHz: the GUI saves that rate.
        auto rateSet=readLine(peer);QVERIFY(!rateSet.isEmpty());
        QCOMPARE(rateSet.value("cmd").toString(),QString("set"));
        QCOMPARE(rateSet.value("sample_rate").toInt(),48000);
        replyJson(peer,QJsonObject{{"ok",true},{"request_id",rateSet.value("request_id")}});
        auto confirm=readLine(peer);QVERIFY(!confirm.isEmpty());
        QCOMPARE(confirm.value("cmd").toString(),QString("get"));
        auto confirmed=newState;confirmed.insert("sample_rate",384000);confirmed.insert("configured_sample_rate",48000);
        confirmed.insert("request_id",confirm.value("request_id"));
        replyJson(peer,confirmed);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(marker),8000);
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(),8000);
        auto *restarted=server.nextPendingConnection();
        auto hello=readLine(restarted);QVERIFY(!hello.isEmpty());
        QCOMPARE(hello.value("cmd").toString(),QString("get"));
        auto afterRestart=newState;afterRestart.insert("sample_rate",48000);afterRestart.insert("configured_sample_rate",48000);
        afterRestart.insert("request_id",hello.value("request_id"));
        replyJson(restarted,afterRestart);
        QTRY_VERIFY(window.ready_&&!window.restarting_);
        // Post-restart format refresh reports the actual new device state.
        auto refresh=readLine(restarted);QVERIFY(!refresh.isEmpty());
        QCOMPARE(refresh.value("cmd").toString(),QString("output_formats"));
        replyJson(restarted,QJsonObject{{"ok",true},{"request_id",refresh.value("request_id")},
            {"sink","new.output"},{"current_format","S32LE"},{"current_rate","48000"},
            {"formats",QJsonArray{"S32LE","S24LE","S16LE"}},{"rates",QJsonArray{48000}}});
        QTRY_COMPARE(window.findChild<QComboBox *>("sampleRate")->currentData().toInt(),48000);
        auto *footer=window.findChild<QComboBox *>("footerSampleRate");
        QVERIFY(footer);
        QTRY_COMPARE(footer->currentData().toInt(),48000);
        // The new device only supports 48 kHz: the selector must drop the
        // old device's 88.2/96/192/384 kHz entries.
        QTRY_COMPARE(footer->count(),1);
        QCOMPARE(window.findChild<QComboBox *>("sampleRate")->count(),1);
        auto *rateStatus=window.findChild<QLabel *>("sampleRateStatus");
        QVERIFY(rateStatus);QVERIFY(rateStatus->text().contains("48000"));
        auto *formatStatus=window.findChild<QLabel *>("outputFormatStatus");
        QVERIFY(formatStatus);QVERIFY(formatStatus->text().contains("new.output"));
        QVERIFY(formatStatus->text().contains("S32LE"));
        QVERIFY(formatStatus->text().contains("48000"));
        // Switch to a device that really supports more rates, then verify the
        // footer dropdown's quick change saves and restarts.
        auto wideState=afterRestart;
        wideState.remove("request_id");
        wideState.insert("target","wide.output");wideState.insert("target_desc","宽采样率设备");
        window.previewState(wideState);
        auto wideFormats=readLine(restarted);QVERIFY(!wideFormats.isEmpty());
        QCOMPARE(wideFormats.value("cmd").toString(),QString("output_formats"));
        replyJson(restarted,QJsonObject{{"ok",true},{"request_id",wideFormats.value("request_id")},
            {"sink","wide.output"},{"current_format","S32LE"},{"current_rate","48000"},
            {"formats",QJsonArray{"S32LE","S24LE","S16LE"}},
            {"rates",QJsonArray{44100,48000,88200,96000,176400,192000,352800,384000}}});
        QTRY_COMPARE(footer->count(),8);
        QCoreApplication::processEvents();
        footer->setCurrentIndex(footer->findData(96000));
        auto quick=readLine(restarted);QVERIFY(!quick.isEmpty());
        QCOMPARE(quick.value("cmd").toString(),QString("set"));
        QCOMPARE(quick.value("sample_rate").toInt(),96000);
        replyJson(restarted,QJsonObject{{"ok",true},{"request_id",quick.value("request_id")}});
        auto confirm2=readLine(restarted);QVERIFY(!confirm2.isEmpty());
        QCOMPARE(confirm2.value("cmd").toString(),QString("get"));
        auto c2=wideState;c2.insert("configured_sample_rate",96000);c2.insert("request_id",confirm2.value("request_id"));
        replyJson(restarted,c2);
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(),8000);
        auto *third=server.nextPendingConnection();
        auto hello3=readLine(third);QVERIFY(!hello3.isEmpty());
        QCOMPARE(hello3.value("cmd").toString(),QString("get"));
        auto s3=wideState;s3.insert("sample_rate",96000);s3.insert("configured_sample_rate",96000);s3.insert("request_id",hello3.value("request_id"));
        replyJson(third,s3);
        QTRY_VERIFY(window.ready_&&!window.restarting_);
        auto refresh3=readLine(third);QVERIFY(!refresh3.isEmpty());
        QCOMPARE(refresh3.value("cmd").toString(),QString("output_formats"));
        replyJson(third,QJsonObject{{"ok",true},{"request_id",refresh3.value("request_id")},
            {"sink","wide.output"},{"current_format","S32LE"},{"current_rate","96000"},
            {"formats",QJsonArray{"S32LE","S24LE","S16LE"}},
            {"rates",QJsonArray{44100,48000,88200,96000,176400,192000,352800,384000}}});
        QTRY_COMPARE(window.findChild<QComboBox *>("sampleRate")->currentData().toInt(),96000);
        QTRY_COMPARE(footer->currentData().toInt(),96000);
        // Changing bit depth also saves and automatically restarts the backend.
        auto *formatCombo=window.findChild<QComboBox *>("outputFormat");
        formatCombo->setCurrentIndex(formatCombo->findData("S24LE"));
        auto formatSet=readLine(third);QVERIFY(!formatSet.isEmpty());
        QCOMPARE(formatSet.value("cmd").toString(),QString("set"));
        QCOMPARE(formatSet.value("output_format").toString(),QString("S24LE"));
        replyJson(third,QJsonObject{{"ok",true},{"request_id",formatSet.value("request_id")}});
        auto confirm3=readLine(third);QVERIFY(!confirm3.isEmpty());
        QCOMPARE(confirm3.value("cmd").toString(),QString("get"));
        auto c3=s3;c3.insert("output_format","S24LE");c3.insert("request_id",confirm3.value("request_id"));
        replyJson(third,c3);
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(),8000);
        auto *fourth=server.nextPendingConnection();
        auto hello4=readLine(fourth);QVERIFY(!hello4.isEmpty());
        QCOMPARE(hello4.value("cmd").toString(),QString("get"));
        auto s4=c3;s4.remove("request_id");s4.insert("output_format","S24LE");s4.insert("request_id",hello4.value("request_id"));
        replyJson(fourth,s4);
        QTRY_VERIFY(window.ready_&&!window.restarting_);
        auto refresh4=readLine(fourth);QVERIFY(!refresh4.isEmpty());
        QCOMPARE(refresh4.value("cmd").toString(),QString("output_formats"));
        replyJson(fourth,QJsonObject{{"ok",true},{"request_id",refresh4.value("request_id")},
            {"sink","wide.output"},{"current_format","S24LE"},{"current_rate","96000"},
            {"formats",QJsonArray{"S32LE","S24LE","S16LE"}},
            {"rates",QJsonArray{44100,48000,88200,96000,176400,192000,352800,384000}}});
        QTRY_COMPARE(formatCombo->currentData().toString(),QString("S24LE"));
        QVERIFY(window.findChild<QLabel *>("outputFormatStatus")->text().contains("S24LE"));
        QFile restarts(marker);QVERIFY(restarts.open(QIODevice::ReadOnly));
        QCOMPARE(restarts.readAll().count('\n'),3);
    }
    void advancedPageHostsDebugControls() {
        MainWindow window(false);
        window.previewState(state());
        window.show();
        QVERIFY(MainWindow::pageCount==9);
        window.setPage(MainWindow::AdvancedPage);
        QCoreApplication::processEvents();
        QCOMPARE(window.pages_->currentIndex(),int(MainWindow::AdvancedPage));
        auto *panel=window.findChild<DebugPanel *>("debugPanel");
        QVERIFY(panel);
        // Every spec has a spin box, and daemon state updates the controls.
        QCOMPARE(panel->findChildren<QDoubleSpinBox *>().size(), int(v4w::kDebugParamCount));
        auto withDebug=state();
        QJsonObject debug{{"eq_q", 2.75}, {"limiter_release_ms", 42.0}};
        withDebug.insert("debug", debug);
        window.previewState(withDebug);
        QCOMPARE(panel->currentDebug().value("eq_q").toDouble(), 2.75);
        QCOMPARE(panel->currentDebug().value("limiter_release_ms").toDouble(), 42.0);

        // Each debug field uses ParameterControl: a slider for coarse jumps
        // plus an editable spin box. Dragging the slider must reach the range
        // ends in one move.
        auto *eqControl=dynamic_cast<ParameterControl *>(panel->findChild<QWidget *>("debug_eq_q"));
        QVERIFY(eqControl);
        auto *slider=eqControl->findChild<QSlider *>();
        QVERIFY(slider);
        slider->setValue(slider->maximum());
        QCOMPARE(panel->currentDebug().value("eq_q").toDouble(), 12.0);
        slider->setValue(slider->minimum());
        QCOMPARE(panel->currentDebug().value("eq_q").toDouble(), 0.3);

        // While the user is typing, a 1 Hz state push must not snap the value
        // back before the edit has been committed.
        auto *spin=eqControl->findChild<QDoubleSpinBox *>();
        QVERIFY(spin);
        spin->setFocus();
        QCoreApplication::processEvents();
        spin->selectAll();
        QTest::keyClicks(spin, "2.75");
        QCoreApplication::processEvents();
        QVERIFY(eqControl->editing());
        QVERIFY2(spin->text().contains("2.75"), qPrintable(spin->text()));
        QJsonObject pushed{{"eq_q", 1.0}};
        auto pushedState=state(); pushedState.insert("debug", pushed);
        window.previewState(pushedState);
        QVERIFY2(spin->text().contains("2.75"), qPrintable(spin->text()));
        QTest::keyClick(spin, Qt::Key_Return);
        QCoreApplication::processEvents();
        QCOMPARE(spin->value(), 2.75);
        spin->clearFocus();
        QCoreApplication::processEvents();
        window.previewState(withDebug);
        QCOMPARE(panel->currentDebug().value("eq_q").toDouble(), 2.75);

        // The old About-page seven-click unlock is gone; --debug just jumps to
        // the Advanced page.
        auto *version=window.findChild<QLabel *>("aboutVersion");
        QVERIFY(version);
        window.setPage(MainWindow::AboutPage);
        for (int i = 0; i < 7; ++i) { QTest::mouseClick(version, Qt::LeftButton); QCoreApplication::processEvents(); }
        QCOMPARE(window.pages_->currentIndex(),int(MainWindow::AboutPage));
        QVERIFY(!window.findChild<QWidget *>("debugDialog"));
        MainWindow other(false);
        other.openDebugConsole();
        QCOMPARE(other.pages_->currentIndex(),int(MainWindow::AdvancedPage));
    }
    void resetButtonConfirmsBeforeReset() {
        MainWindow window(false);
        window.previewState(state());
        window.show();
        QCoreApplication::processEvents();
        auto *reset=window.findChild<QPushButton *>("resetAll");
        auto *save=window.findChild<QPushButton *>("saveGlobal");
        QVERIFY(reset&&save);
        QVERIFY(reset->mapTo(&window,QPoint(0,0)).x() < save->mapTo(&window,QPoint(0,0)).x());
        QVERIFY(reset->isEnabled());
        bool saw=false;
        QString message;
        QTimer closer;
        closer.setInterval(10);
        QObject::connect(&closer,&QTimer::timeout,[&]{
            if(auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                saw=true;message=box->text();box->reject();
            }
        });
        closer.start();
        reset->click();
        closer.stop();
        QVERIFY(saw);
        QVERIFY(message.contains("确定"));
        QVERIFY(message.contains("重置"));
    }
    void ordinaryWheelScrollsParent() {
        WheelGuard guard;qApp->installEventFilter(&guard);QScrollArea area;area.resize(400,200);auto *content=new QWidget;auto *layout=new QVBoxLayout(content);auto *control=new ParameterControl(0,100,1,50,{});layout->addWidget(control);auto *spacer=new QWidget;spacer->setFixedHeight(1200);layout->addWidget(spacer);area.setWidget(content);area.setWidgetResizable(true);area.show();QCoreApplication::processEvents();
        auto *spin=control->findChild<QDoubleSpinBox *>();const auto global=spin->mapToGlobal(spin->rect().center());
        QWheelEvent event(spin->rect().center(),global,QPoint(),QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(spin,&event);
        QCOMPARE(control->value(),50.);QVERIFY(area.verticalScrollBar()->value()>0);qApp->removeEventFilter(&guard);
    }
    void optionalScreenshots() {
        const auto output=qEnvironmentVariable("V4W_UI_SCREENSHOTS");if(output.isEmpty())QSKIP("Set V4W_UI_SCREENSHOTS to render all pages");
        QDir().mkpath(output);MainWindow window(false);window.previewState(state());
        const auto original=qApp->palette();
        for(bool dark:{false,true}) {
            QPalette palette=original;
            if(dark){palette.setColor(QPalette::Window,QColor("#20242b"));palette.setColor(QPalette::WindowText,QColor("#e9eef5"));palette.setColor(QPalette::Base,QColor("#151920"));palette.setColor(QPalette::AlternateBase,QColor("#292f38"));palette.setColor(QPalette::Text,QColor("#e9eef5"));palette.setColor(QPalette::Button,QColor("#313844"));palette.setColor(QPalette::ButtonText,QColor("#e9eef5"));palette.setColor(QPalette::Highlight,QColor("#78adff"));palette.setColor(QPalette::HighlightedText,QColor("#101827"));}
            qApp->setPalette(palette);
            for(const auto size:{QSize(900,600),QSize(1024,768),QSize(1440,900)}) {
                window.resize(size);window.show();
                for(int page=0;page<MainWindow::pageCount;++page){window.setPage(page);QCoreApplication::processEvents();QVERIFY(window.grab().save(output+QString("/%1-page-%2-%3x%4.png").arg(dark?"dark":"light").arg(page).arg(size.width()).arg(size.height())));}
            }
        }
        qApp->setPalette(original);
    }
};
QTEST_MAIN(GuiUiTest)
#include "gui_ui_test.moc"
