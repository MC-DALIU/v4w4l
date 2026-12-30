// SPDX-License-Identifier: GPL-3.0-only
#include "MainWindow.h"
#include "EqEditor.h"
#include "ParameterControl.h"
#include "AdaptiveCards.h"
#include "DebugPanel.h"
#include "StereoMeter.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLineEdit>
#include <QFile>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextBrowser>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QSignalBlocker>
#include <QSysInfo>
#include <QUrl>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
#ifndef V4W_VERSION
#define V4W_VERSION "0.0.0"
#endif
#ifndef V4W_RELEASE_TAG
#define V4W_RELEASE_TAG "dev"
#endif

namespace v4w::gui {
static QFormLayout *form(QGroupBox *box){return static_cast<QFormLayout *>(box->layout());}
static void adaptive(QWidget *page){auto *cards=new AdaptiveCards(page);static_cast<QVBoxLayout *>(page->layout())->addWidget(cards);page->setProperty("adaptiveCards",QVariant::fromValue(static_cast<QObject *>(cards)));}
QWidget *MainWindow::makeEqPage() {
    auto *w=page("均衡器","18 段均衡 · 对数频率 / 等比例 dB · 对比和预设只改变 EQ 增益");
    auto *box=card(w,"图形编辑器");auto *f=form(box);toggle(f,"启用均衡器","eq_enabled");
    eq_=new EqEditor;f->addRow(eq_);eq_->onChanged=[this](const eq::Gains &g){edit("eq_gains",EqPresetStore::jsonGains(g));};
    auto *presets=card(w,"EQ 局部预设");
    presets->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    auto *pf=form(presets);pf->setContentsMargins(14,16,14,12);
    auto *row=new QWidget;row->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    auto *h=new QHBoxLayout(row);h->setContentsMargins(0,0,0,0);h->setSpacing(8);
    auto *hint=new QLabel("只读写本机的 18 段增益；打开 JSON / VPF 时仅提取 EQ 曲线。");
    hint->setWordWrap(true);hint->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    auto *open=new QPushButton("打开 EQ…"),*save=new QPushButton("保存 EQ…");
    h->addWidget(hint,1);h->addWidget(open);h->addWidget(save);pf->addRow(row);
    presets->setToolTip("不改变 EQ 开关或全局参数；文件只含 18 段线性增益。");
    connect(open,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getOpenFileName(this,"打开 EQ 局部预设",{},"EQ / V4W4L JSON (*.json);;ViPER preset (*.vpf)");if(path.isEmpty())return;eq::Gains g;QString error;if(!EqPresetStore::read(path,g,error)){QMessageBox::warning(this,"EQ 预设",error);return;}eq_->applyUserGains(g,"打开 EQ 预设");});
    connect(save,&QPushButton::clicked,this,[this]{auto path=QFileDialog::getSaveFileName(this,"保存 EQ 局部预设",QDir::homePath()+"/v4w-eq.json","EQ JSON (*.json)");if(path.isEmpty())return;if(!path.endsWith(".json",Qt::CaseInsensitive))path+=".json";QString error;if(!EqPresetStore::save(path,eq_->gains(),error))QMessageBox::warning(this,"EQ 预设",error);else report("EQ 局部预设已保存（18 段增益）");});
    return w;
}
QWidget *MainWindow::makeTonePage() {
    auto *w=page("音色","保留现有 ViPER 模式；重置按钮只恢复对应参数");adaptive(w);
    auto *f=form(card(w,"ViPER Bass"));toggle(f,"启用低音增强","bass_enabled");choice(f,"模式","bass_mode",{"Natural","Pure Bass"});
    parameter(f,"扬声器口径","bass_spk",40,125,1,60," mm");parameter(f,"低音水平 (raw)","bass_gain",0,7,.1,0);
    f=form(card(w,"ViPER Clarity"));toggle(f,"启用清晰度增强","clarity_enabled");choice(f,"模式","clarity_mode",{"Natural","OZone+","X-HiFi"});
    auto *clarity=parameter(f,"清晰度等效增益","clarity_gain",0,20*std::log10(3.6),.01,0," dB",[](double db){return std::clamp((std::pow(10.,db/20.)-1)/1.3,0.,2.);},[](double raw){return 20*std::log10(1+1.3*raw);});
    clarity->setToolTip("当前引擎等效增益：20 log10(1 + 1.3 × raw)，内部保留原始模式和 raw 参数。");
    f=form(card(w,"Tube"));toggle(f,"启用 Tube 胆机模拟","tube_enabled");return w;
}
QWidget *MainWindow::makeDynamicsPage() {
    auto *w=page("动态","压缩与自动音量各自独立。前瞻输出保护位于设置页的音频基础卡片。");adaptive(w);
    auto *f=form(card(w,"压缩器"));toggle(f,"启用压缩器","comp_enabled");parameter(f,"阈值","comp_threshold",-60,0,.1,-20," dB");parameter(f,"比率","comp_ratio",1,20,.1,4," :1");parameter(f,"启动时间","comp_attack",1,200,1,10," ms");parameter(f,"释放时间","comp_release",10,1000,1,100," ms");parameter(f,"补偿增益","comp_makeup",0,24,.1,0," dB");
    f=form(card(w,"SmartVolume 自动音量"));toggle(f,"启用 SmartVolume","sv_enabled");parameter(f,"目标音量","sv_target",-60,0,.1,-18," dB");parameter(f,"最大增益（线性）","sv_max_gain",1,10,.1,4," ×");parameter(f,"作用强度","sv_strength",0,1,.01,.5);return w;
}
QWidget *MainWindow::makeSpacePage() {
    auto *w=page("空间","混响、声场扩展与耳机效果独立控制，不自动切换其他音效");adaptive(w);
    auto *f=form(card(w,"Reverb 环境模拟"));toggle(f,"启用混响","reverb_enabled");
    for(const auto &item:QList<QPair<QString,QString>>{{"房间大小","reverb_room"},{"阻尼","reverb_damp"},{"湿声","reverb_wet"},{"宽度","reverb_width"}})parameter(f,item.first,item.second,0,1,.01,item.second=="reverb_wet"?.3:item.second=="reverb_width"?.7:.5);
    f=form(card(w,"3D Surround"));toggle(f,"启用声场扩展","spatial_enabled");parameter(f,"声场宽度","spatial_width",1,3,.01,1," ×");
    f=form(card(w,"VHE 耳机核擎"));toggle(f,"启用 VHE","vhe_enabled");choice(f,"房间模式","vhe_room",{"房间 0","房间 1","房间 2","房间 3","房间 4"})->setToolTip("沿用引擎现有的五档房间编号 0…4；此处不推测房间名称。");
    f=form(card(w,"Cure+"));toggle(f,"启用 Cure+","cure_enabled");choice(f,"Cure+ 等级","cure_level",{"轻微","适中","极端"});return w;
}
QWidget *MainWindow::makeConvolutionPage() {
    auto *w=page("卷积","加载本地脉冲响应文件；路径与增益以 daemon 返回状态为准");
    auto *f=form(card(w,"Convolver"));toggle(f,"启用卷积","conv_enabled");parameter(f,"IR 增益（线性）","conv_gain",0,2,.01,1," ×");
    irPath_=new QLineEdit;irPath_->setObjectName("irPath");irPath_->setReadOnly(true);irPath_->setPlaceholderText("尚未加载 IR");f->addRow("当前 IR",irPath_);auto *load=new QPushButton("选择并加载 IR…");f->addRow(load);
    connect(load,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getOpenFileName(this,"选择脉冲响应",QString(),"Impulse response (*.irs *.wav);;所有文件 (*)");if(path.isEmpty())return;const auto gain=static_cast<ParameterControl *>(bindings_["conv_gain"].widget)->value();client_.command({{"cmd","load_ir"},{"path",path},{"gain",gain}},[this,path](bool ok,const auto &reply){if(ok){++editRevision_;setModified(true);}else QMessageBox::warning(this,"加载 IR",QString("无法加载 %1\n%2").arg(QFileInfo(path).fileName(),reply.value("error").toString("未知错误")));});});return w;
}
QWidget *MainWindow::makePresetPage() {
    auto *w=page("预设","保存与加载全部音效。EQ 局部预设请前往均衡器页。");
    auto *v=static_cast<QVBoxLayout *>(w->layout());auto *toolbar=new QHBoxLayout;
    auto *save=new QPushButton("保存"),*saveAs=new QPushButton("另存为…"),*open=new QPushButton("加载全局配置…"),*refresh=new QPushButton("↻");refresh->setToolTip("重新扫描预设来源");refresh->setFixedWidth(32);
    auto *add=new QToolButton;add->setText("添加");add->setPopupMode(QToolButton::InstantPopup);auto *addMenu=new QMenu(add);
    auto *more=new QToolButton;more->setText("更多");more->setPopupMode(QToolButton::InstantPopup);auto *menu=new QMenu(more);
    auto *exportAction=menu->addAction("导出 .vpf（兼容）…",this,[this]{saveGlobal(true);});exportAction->setToolTip("兼容格式不能完整保存 IR 路径、声道平衡及所有引擎字段；完整音效推荐 JSON。");menu->setToolTipsVisible(true);more->setMenu(menu);
    toolbar->addWidget(save);toolbar->addWidget(saveAs);toolbar->addWidget(open);toolbar->addStretch();toolbar->addWidget(add);toolbar->addWidget(refresh);toolbar->addWidget(more);v->addLayout(toolbar);
    auto *search=new QLineEdit;search->setPlaceholderText("搜索预设库…");search->setClearButtonEnabled(true);v->addWidget(search);
    auto *body=new QHBoxLayout;auto *list=new QListWidget;list->setObjectName("globalPresetList");list->setMinimumHeight(180);list->setMaximumHeight(320);auto *details=new QLabel("选择预设查看详情，然后明确加载全局音效。");details->setWordWrap(true);details->setAlignment(Qt::AlignTop);details->setMinimumWidth(180);body->addWidget(list,3);body->addWidget(details,2);v->addLayout(body);
    auto *empty=new QLabel("预设库为空。\n用工具栏“添加”把预设文件或文件夹加入库，或用“加载全局配置”直接打开文件。");empty->setWordWrap(true);v->addWidget(empty);
    auto *loadSelected=new QPushButton("加载所选全局音效");loadSelected->setEnabled(false);
    auto *removeSource=new QPushButton("从库中移除");removeSource->setEnabled(false);
    auto *actions=new QHBoxLayout;actions->addWidget(loadSelected);actions->addWidget(removeSource);actions->addStretch();v->addLayout(actions);
    auto *description=new QLabel("双击条目直接加载；新保存的音效不会改变设备和 Quantum，预设库只记录你添加过的位置。");description->setToolTip("新配置 v2 只含音效。旧版 v1 文件采用合并读取，缺少字段保持当前值；旧文件中的 Quantum 沿用兼容行为。");v->addWidget(description);
    connect(save,&QPushButton::clicked,this,&MainWindow::saveCurrent);connect(saveAs,&QPushButton::clicked,this,&MainWindow::saveAs);connect(open,&QPushButton::clicked,this,[this]{loadGlobal(QFileDialog::getOpenFileName(this,"加载全局音效配置",{}, "V4W4L JSON (*.json);;ViPER preset (*.vpf)"));});

    auto readSources=[] {
        QSettings settings("V4W4L","v4w-gui");
        QStringList sources=settings.value("ui/presetSources").toStringList();
        if(sources.isEmpty()) {
            // Seed once from the folder of the last used preset instead of
            // guessing fixed system directories.
            const QString last=settings.value("ui/lastPreset").toString();
            const QString dir=QFileInfo(last).absolutePath();
            if(!last.isEmpty() && QFileInfo(dir).isDir()) { sources<<dir; settings.setValue("ui/presetSources",sources); }
        }
        return sources;
    };
    auto writeSources=[](const QStringList &sources){QSettings("V4W4L","v4w-gui").setValue("ui/presetSources",sources);};
    auto readHidden=[] {return QSettings("V4W4L","v4w-gui").value("ui/presetHidden").toStringList();};
    auto writeHidden=[](const QStringList &hidden){QSettings("V4W4L","v4w-gui").setValue("ui/presetHidden",hidden);};
    auto scan=[list,empty,search,readSources,readHidden] {
        list->clear();
        QStringList seen;const QStringList hidden=readHidden();
        for(const auto &source:readSources()) {
            const QFileInfo info(source);
            QList<QFileInfo> files;
            if(info.isDir()) {
                const QDir dir(source);
                files=dir.entryInfoList({"*.json","*.vpf"},QDir::Files,QDir::Name);
            } else if(info.isFile()) files<<info;
            for(const auto &file:files) {
                if(seen.contains(file.absoluteFilePath())||hidden.contains(file.absoluteFilePath())) continue;
                QString format="VPF 兼容";
                if(file.suffix().compare("json",Qt::CaseInsensitive)==0) {
                    QFile f(file.absoluteFilePath());
                    if(!f.open(QIODevice::ReadOnly)||f.size()>4*1024*1024) continue;
                    const auto o=QJsonDocument::fromJson(f.readAll()).object();
                    if(o.value("format")!="v4w4l-preset") continue;
                    format="V4W4L JSON";
                }
                seen<<file.absoluteFilePath();
                auto *item=new QListWidgetItem(file.completeBaseName()+"  ·  "+format,list);
                item->setData(Qt::UserRole,file.absoluteFilePath());
                item->setData(Qt::UserRole+1,source);
                item->setToolTip(file.absoluteFilePath());
                item->setHidden(!item->text().contains(search->text(),Qt::CaseInsensitive));
            }
        }
        empty->setVisible(!list->count());
        list->setVisible(list->count());
    };
    scan();
    connect(refresh,&QPushButton::clicked,this,scan);
    connect(addMenu->addAction("添加预设文件…"),&QAction::triggered,this,[this,scan,readSources,writeSources,readHidden,writeHidden]{
        const auto files=QFileDialog::getOpenFileNames(this,"添加预设到库",{}, "V4W4L JSON (*.json);;ViPER preset (*.vpf)");
        if(files.isEmpty()) return;
        auto sources=readSources();auto hidden=readHidden();
        for(const auto &path:files){if(!sources.contains(path))sources<<path;hidden.removeAll(path);}
        writeSources(sources);writeHidden(hidden);
        scan();
    });
    connect(addMenu->addAction("添加文件夹…"),&QAction::triggered,this,[this,scan,readSources,writeSources]{
        const auto dir=QFileDialog::getExistingDirectory(this,"添加预设文件夹到库");
        if(dir.isEmpty()) return;
        auto sources=readSources();
        if(!sources.contains(dir)) sources<<dir;
        writeSources(sources);
        scan();
    });
    add->setMenu(addMenu);
    connect(search,&QLineEdit::textChanged,this,[list](const QString &text){for(int i=0;i<list->count();++i)list->item(i)->setHidden(!list->item(i)->text().contains(text,Qt::CaseInsensitive));});
    connect(list,&QListWidget::currentItemChanged,this,[details,loadSelected,removeSource](QListWidgetItem *item){
        loadSelected->setEnabled(item!=nullptr);removeSource->setEnabled(item!=nullptr);
        if(!item) return;
        const QFileInfo file(item->data(Qt::UserRole).toString());
        details->setText(QString("%1\n\n全局音效 · %2\n%3 bytes\n\n%4").arg(file.completeBaseName(),file.suffix().toUpper(),QString::number(file.size()),file.absoluteFilePath()));
    });
    connect(removeSource,&QPushButton::clicked,this,[this,list,scan,readSources,writeSources,readHidden,writeHidden]{
        auto *item=list->currentItem();if(!item)return;
        const QString file=item->data(Qt::UserRole).toString();
        const QString source=item->data(Qt::UserRole+1).toString();
        if(source==file) {
            // The source was this very file: drop it from the library.
            auto sources=readSources();sources.removeAll(source);writeSources(sources);
        } else {
            // The source is a folder: hide this one preset, keep the folder.
            auto hidden=readHidden();if(!hidden.contains(file))hidden<<file;writeHidden(hidden);
        }
        scan();
    });
    connect(list,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem *item){if(item)loadGlobal(item->data(Qt::UserRole).toString());});
    menu->addAction("恢复已移除的预设",this,[scan,readHidden,writeHidden]{writeHidden(QStringList{});scan();});
    connect(loadSelected,&QPushButton::clicked,this,[this,list]{if(list->currentItem())loadGlobal(list->currentItem()->data(Qt::UserRole).toString());});
    return w;
}


QWidget *MainWindow::makeAboutPage() {
    auto *w=page("关于","版本、许可与运行环境。程序不含任何原版 ViPER4Windows 资源。");

    // Sections use a grid rather than the shared form-card helper: only a
    // height-for-width value label keeps long Chinese prose wrapped *and* the
    // key/value columns aligned, which is what QFormLayout fails at here.
    auto section=[this,w](const QString &title) {
        auto *box=new QGroupBox(title);
        auto *grid=new QGridLayout(box);
        grid->setContentsMargins(14,20,14,14);
        grid->setHorizontalSpacing(14);
        grid->setVerticalSpacing(10);
        grid->setColumnStretch(1,1);
        box->setMaximumWidth(1000);
        auto *cards=static_cast<AdaptiveCards *>(w->property("adaptiveCards").value<QObject *>());
        if(cards)cards->addCard(box);else static_cast<QVBoxLayout *>(w->layout())->addWidget(box);
        return grid;
    };
    auto addRow=[](QGridLayout *grid,int row,const QString &key,const QString &value,const QString &name=QString()) {
        auto *keyLabel=new QLabel(key);keyLabel->setAlignment(Qt::AlignLeft|Qt::AlignTop);
        auto *valueLabel=new QLabel(value);valueLabel->setWordWrap(true);
        valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        QSizePolicy policy(QSizePolicy::Expanding,QSizePolicy::Minimum);
        policy.setHeightForWidth(true);
        valueLabel->setSizePolicy(policy);
        if(!name.isEmpty())valueLabel->setObjectName(name);
        grid->addWidget(keyLabel,row,0);grid->addWidget(valueLabel,row,1);
        return valueLabel;
    };

    auto *info=section("V4W4L");
    versionLabel_=addRow(info,0,"版本",QString::fromLatin1(V4W_RELEASE_TAG),"aboutVersion");
    versionLabel_->setToolTip("内部调试参数已移至左侧「高级」页面。");
    addRow(info,1,"许可","GPL-3.0-only","aboutLicense");
    addRow(info,2,"项目","非官方互操作实现：把 ViPER4Windows 1.0.5.4 的播放端音效重写为 Linux / PipeWire 原生 DSP 与 Qt6 控制台。");
    addRow(info,3,"作者","V4W4L contributors");

    auto *env=section("运行环境");
    addRow(env,0,"Qt 运行时",QString::fromLatin1(qVersion()));
    addRow(env,1,"操作系统",QSysInfo::prettyProductName()+"（内核 "+QSysInfo::kernelVersion()+"，"+QSysInfo::currentCpuArchitecture()+"）");
    envStatus_=addRow(env,2,"后端状态","未连接","aboutBackendStatus");
    envTarget_=addRow(env,3,"输出设备","—","aboutTarget");
    envEngine_=addRow(env,4,"引擎","采样率 — · 处理块 —","aboutEngine");

    auto *legal=section("法律与边界");
    const QStringList notes{
        "本项目与 ViPERs Audio 无关联，不是官方项目。",
        "仓库不包含原版 ViPER4Windows 的二进制、IRS、预设或语言文件；这些需要用户自备。",
        "程序不读取、不内嵌任何原版 EQ 数值；EQ 页面只处理用户自己的 18 段增益文件。",
        "DSP 为行为近似实现，未与原版做逐样本校准或 ABX，不能宣称完全复刻。"};
    for(int i=0;i<notes.size();++i) {
        auto *label=new QLabel(notes[i]);label->setWordWrap(true);
        QSizePolicy policy(QSizePolicy::Expanding,QSizePolicy::Minimum);
        policy.setHeightForWidth(true);
        label->setSizePolicy(policy);
        legal->addWidget(label,i,0,1,2);
    }

    auto *actions=new QWidget;auto *row=new QHBoxLayout(actions);row->setContentsMargins(0,0,0,0);row->setSpacing(8);
    auto *diagnostics=new QPushButton("复制诊断信息");diagnostics->setObjectName("aboutDiagnostics");
    diagnostics->setToolTip("把版本、后端与设备状态复制到剪贴板，便于反馈问题。");
    auto *docs=new QPushButton("打开文档目录");docs->setObjectName("aboutDocs");
    QString docsDir;
    for (const QString &candidate : {QStringLiteral("/usr/share/doc/v4w4l"),
                                     QStringLiteral("/usr/local/share/doc/v4w4l")}) {
        if(QFileInfo(candidate).isDir()) { docsDir=candidate; break; }
    }
    if(docsDir.isEmpty()) { docs->setEnabled(false);docs->setToolTip("未找到安装的文档目录（源码构建时属正常）。"); }
    else docs->setToolTip(docsDir);
    row->addWidget(diagnostics);row->addWidget(docs);row->addStretch();
    static_cast<QVBoxLayout *>(w->layout())->addWidget(actions);

    connect(docs,&QPushButton::clicked,this,[this,docsDir]{
        if(docsDir.isEmpty())return;
        if(!QDesktopServices::openUrl(QUrl::fromLocalFile(docsDir)))report("无法打开文档目录：" + docsDir);
    });
    connect(diagnostics,&QPushButton::clicked,this,[this]{
        QStringList lines;
        lines << QString("V4W4L %1 (%2)").arg(QString::fromLatin1(V4W_RELEASE_TAG),QString::fromLatin1(V4W_VERSION));
        lines << "Qt " + QString::fromLatin1(qVersion());
        lines << QSysInfo::prettyProductName() + " / kernel " + QSysInfo::kernelVersion();
        lines << "current sound: " + presetName_->text();
        lines << "control: " + controlStatus_->text();
        lines << "route: " + routeStatus_->text();
        lines << "target: " + targetLabel_->text();
        lines << QString("engine: 采样率 %1 Hz · 当前块 %2 · ")
                     .arg(lastState_.value("sample_rate").toInt(0))
                     .arg(lastState_.value("process_quantum").toInt(0))
              + quantumStatus_->text();
        if(auto *reduction=findChild<QLabel *>("limiterReduction"))
            lines << "safety limiter: " + reduction->text();
        QApplication::clipboard()->setText(lines.join('\n'));
        report("诊断信息已复制到剪贴板");
    });
    return w;
}

QWidget *MainWindow::makeAdvancedPage() {
    auto *w=page("高级","内部 DSP 调参（DebugTuning）；属于当前音效，会随 JSON 预设一起保存与加载。");
    debugPanel_=new DebugPanel(&client_,w);
    debugPanel_->onEdited=[this]{++editRevision_;setModified(true);};
    static_cast<QVBoxLayout *>(w->layout())->addWidget(debugPanel_,1);
    return w;
}
QWidget *MainWindow::makeSettingsPage() {
    auto *w=page("设置","音频基础、声道校验、引擎配置与后端管理。");
    auto *audioCard=card(w,"音频基础");audioSettings_=audioCard;
    auto *f=form(audioCard);auto encode=[](double db){return std::pow(10.,db/20.);};auto decode=[](double g){return 20.*std::log10(std::max(g,1e-6));};
    parameter(f,"前置增益","pre",-60,12,.1,0," dB",encode,decode);parameter(f,"后置增益","post",-60,12,.1,0," dB",encode,decode);parameter(f,"声道平衡","pan",-1,1,.01,0);
    toggle(f,"左右声道交换（硬件左右反了才开）","swap_channels");
    auto *safety=toggle(f,"启用输出安全限幅（建议保持开启）","output_safety_enabled");
    safety->setChecked(true);
    safety->setToolTip("4 ms 前瞻、4× 插值估计 true-peak。关闭后不再压低过载采样，输出可能越过满刻度并在设备端削波。");
    auto *ceiling=parameter(f,"输出上限","output_ceiling_db",-12,0,.1,-1," dBFS");
    ceiling->setToolTip("安全限幅的目标上限（dBFS）。−1 dBTP 给 DAC 与编码器留 1 dB 余量；调高更响但余量更小，调低更保守。");
    auto syncSafety=[this,ceiling](bool on){ceiling->setEnabled(on);if(outputMeter_)outputMeter_->setLimitEnabled(on);};
    connect(safety,&QCheckBox::toggled,this,syncSafety);syncSafety(safety->isChecked());
    auto *reduction=new QLabel("—");reduction->setObjectName("limiterReduction");f->addRow("限幅介入量",reduction);
    auto *latency=new QLabel("开启时安全限幅固定增加 4 ms 延迟（全局旁路也保留该级）；关闭后不再压低过载采样，输出可能越过满刻度并在设备端削波。它是安全网，不是响度处理，也不能修复上游已产生的失真。");
    latency->setWordWrap(true);f->addRow(latency);
    auto *test=new QPushButton("播放左声道校验音（1 秒 · −30 dBFS）…");f->addRow(test);connect(test,&QPushButton::clicked,this,[this]{runChannelTest();});
    auto *quantumCard=card(w,"引擎 Quantum");quantumSettings_=quantumCard;
    f=form(quantumCard);scene_=new QComboBox;scene_->setObjectName("scene");scene_->addItems({"音乐（256）","电影（512）","游戏（128）","自定义"});f->addRow("音频场景",scene_);
    quantum_=new QComboBox;quantum_->setObjectName("quantum");quantum_->addItems({"128","256","512","1024"});f->addRow("保存的 Quantum",quantum_);
    quantumStatus_=new QLabel("已保存 — · 启动 — · 当前块 —");quantumStatus_->setWordWrap(true);f->addRow(quantumStatus_);auto *note=new QLabel("更改只保存待用值；可在下方点击「重启后端」使其生效。");note->setWordWrap(true);f->addRow(note);
    auto submit=[this](int q){client_.command({{"cmd","set_quantum"},{"quantum",q}},[this](bool ok,const auto &reply){if(ok)report(reply.value("restart_required").toBool()?"Quantum 已保存；需重启 v4wd":"Quantum 已保存");});};
    connect(scene_,&QComboBox::currentIndexChanged,this,[this,submit](int i){if(applying_||!ready_||i==3)return;const int q=i==0?256:i==1?512:128;{QSignalBlocker b(quantum_);quantum_->setCurrentText(QString::number(q));}submit(q);});
    connect(quantum_,&QComboBox::currentTextChanged,this,[this,submit](const QString &text){if(applying_||!ready_)return;{QSignalBlocker b(scene_);scene_->setCurrentIndex(3);}submit(text.toInt());});
    // High-quality output: sample rate (engine + PipeWire graph clock) and the
    // hardware sink's sample format. App-level settings, never in presets.
    auto *outputCard=card(w,"输出格式（高音质）");outputFormatSettings_=outputCard;
    f=form(outputCard);
    auto *outputRow=new QWidget;outputRow->setObjectName("outputSettingsRow");
    auto *outputRowLayout=new QHBoxLayout(outputRow);outputRowLayout->setContentsMargins(0,0,0,0);outputRowLayout->setSpacing(10);
    auto *rateLabel=new QLabel("采样率");
    sampleRate_=new QComboBox;sampleRate_->setObjectName("sampleRate");
    for(int rate:{44100,48000,88200,96000,176400,192000,352800,384000})
        sampleRate_->addItem(QString::number(rate)+" Hz",rate);
    auto *formatLabel=new QLabel("位深 / 输出格式");
    outputFormat_=new QComboBox;outputFormat_->setObjectName("outputFormat");
    outputFormat_->addItem("自动（设备最高支持）","AUTO");
    outputRowLayout->addWidget(rateLabel);outputRowLayout->addWidget(sampleRate_);
    outputRowLayout->addSpacing(18);
    outputRowLayout->addWidget(formatLabel);outputRowLayout->addWidget(outputFormat_);
    outputRowLayout->addStretch();
    f->addRow(outputRow);
    sampleRateStatus_=new QLabel("当前引擎采样率 —");sampleRateStatus_->setObjectName("sampleRateStatus");sampleRateStatus_->setWordWrap(true);f->addRow(sampleRateStatus_);
    outputFormatStatus_=new QLabel("当前输出格式 —");outputFormatStatus_->setObjectName("outputFormatStatus");outputFormatStatus_->setWordWrap(true);f->addRow(outputFormatStatus_);
    auto *refreshFormats=new QPushButton("刷新输出设备格式");f->addRow(refreshFormats);
    auto *hqNote=new QLabel("采样率与位深放在同一行；当前输出设备与格式会自动检测，切换输出设备后也会自动刷新。"
                            "更改任意一项后会自动重启后端使设置生效。两项都是应用级设置，不写进预设。");
    hqNote->setWordWrap(true);f->addRow(hqNote);
    connect(sampleRate_,&QComboBox::currentIndexChanged,this,[this](int){
        if(applying_||!ready_||restarting_)return;
        submitSampleRate(sampleRate_->currentData().toInt());
    });
    connect(outputFormat_,&QComboBox::currentIndexChanged,this,[this](int){
        if(applying_||!ready_||restarting_)return;
        const QString format=outputFormat_->currentData().toString();
        client_.command({{"cmd","set"},{"output_format",format}},[this,format](bool ok,const auto &){
            if(!ok)return;
            configuredOutputFormat_=format;
            const QString message=QString("输出位深已设为 %1；正在自动重启后端…")
                .arg(format=="AUTO"?QString("自动"):format);
            report(message);
            requestAutoRestart(message);
        });
    });
    connect(refreshFormats,&QPushButton::clicked,this,[this]{refreshOutputFormats();});
    f=form(card(w,"控制端"));
    auto *actions=new QWidget;auto *row=new QHBoxLayout(actions);row->setContentsMargins(0,0,0,0);
    refreshButton_=new QPushButton("读取后端实际状态");
    restartButton_=new QPushButton("重启后端");restartButton_->setObjectName("restartBackend");
    restartButton_->setToolTip("仅重启当前用户的 v4w.service；播放可能短暂中断，无需关闭控制面板。");
    row->addWidget(refreshButton_);row->addWidget(restartButton_);row->addStretch();f->addRow(actions);
    restartStatus_=new QLabel;restartStatus_->setObjectName("backendRestartStatus");
    restartStatus_->setTextFormat(Qt::PlainText);restartStatus_->setWordWrap(true);restartStatus_->hide();f->addRow(restartStatus_);
    connect(refreshButton_,&QPushButton::clicked,this,[this]{client_.refresh();});
    connect(restartButton_,&QPushButton::clicked,this,&MainWindow::restartBackend);
    // Window/tray preferences are GUI-local: they never reach the daemon, so
    // they are not part of any preset.
    f=form(card(w,"窗口与托盘"));
    closeToTrayCheck_=new QCheckBox("关闭窗口时收到托盘（音乐继续处理）");
    closeToTrayCheck_->setObjectName("closeToTray");
    closeToTrayCheck_->setChecked(closeToTray());
    f->addRow(closeToTrayCheck_);
    connect(closeToTrayCheck_,&QCheckBox::toggled,this,[this](bool on){setCloseToTray(on);});
    startAtLoginCheck_=new QCheckBox("登录时自动启动（收在托盘里）");
    startAtLoginCheck_->setObjectName("startAtLogin");
    startAtLoginCheck_->setChecked(startAtLogin());
    f->addRow(startAtLoginCheck_);
    connect(startAtLoginCheck_,&QCheckBox::toggled,this,[this](bool on){setStartAtLogin(on);});
    updateTrayPreferencesUi();
    auto *uiNote=new QLabel("这两项只影响控制面板本身，不写进预设，也不改变已经加载的音效。");
    uiNote->setWordWrap(true);f->addRow(uiNote);
    return w;
}
}
