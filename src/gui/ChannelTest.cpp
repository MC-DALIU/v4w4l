// SPDX-License-Identifier: GPL-3.0-only
#include "MainWindow.h"
#include <QByteArray>
#include <QDataStream>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryFile>
#include <QDir>
#include <cmath>
namespace v4w::gui {
void MainWindow::runChannelTest() {
    QTemporaryFile file(QDir::tempPath()+"/v4w-channel-test-XXXXXX.wav");
    if(!file.open()){QMessageBox::warning(this,"声道测试",file.errorString());return;}
    const quint32 frames=48000,bytes=frames*4;QByteArray wav;QDataStream out(&wav,QIODevice::WriteOnly);out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF",4);out<<quint32(36+bytes);out.writeRawData("WAVEfmt ",8);out<<quint32(16)<<quint16(1)<<quint16(2)<<quint32(48000)<<quint32(192000)<<quint16(4)<<quint16(16);out.writeRawData("data",4);out<<bytes;
    for(quint32 i=0;i<frames;++i){double envelope=std::min({1.,i/480.,(frames-1-i)/480.});out<<qint16(std::lround(32767*.0316227766*envelope*std::sin(2*3.141592653589793*1000*i/48000)))<<qint16(0);}
    if(file.write(wav)!=wav.size()||!file.flush()){QMessageBox::warning(this,"声道测试","无法写入临时测试音");return;}
    QProcess player;player.start("pw-play",{file.fileName()});if(!player.waitForStarted(1500)){QMessageBox::warning(this,"声道测试","无法启动 pw-play；未播放且未修改设置。");return;}
    QMessageBox box(QMessageBox::Question,"声道测试","左声道校验音正在播放。\n你听到哪一侧？回答仅用于说明，不会自动修改参数。",QMessageBox::NoButton,this);
    auto *left=box.addButton("左侧",QMessageBox::AcceptRole);auto *right=box.addButton("右侧",QMessageBox::ActionRole);box.addButton("没听到 / 取消",QMessageBox::RejectRole);
    bool failed=false;connect(&player,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),&box,[&](int exitCode,QProcess::ExitStatus status){if(exitCode!=0||status!=QProcess::NormalExit){failed=true;box.setText("pw-play 播放失败："+QString::fromUtf8(player.readAllStandardError()));left->setEnabled(false);right->setEnabled(false);}});
    box.exec();
    if(player.state()!=QProcess::NotRunning){player.terminate();if(!player.waitForFinished(500)){player.kill();player.waitForFinished(500);}}
    if(failed)return;
    if(box.clickedButton()==left)QMessageBox::information(this,"声道测试","你已人工确认本次测试音从左侧发出；这不是持续音频健康监测。");
    else if(box.clickedButton()==right)QMessageBox::information(this,"声道测试","请在设置页手动调整“左右声道交换”，再重新测试。未自动修改任何参数。");
}
}
