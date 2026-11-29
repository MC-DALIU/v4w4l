// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QWidget>
#include <QGridLayout>
#include <QResizeEvent>
#include <QVector>
namespace v4w::gui {
// Reflows whole cards, keeping each control row intact on smaller displays.
class AdaptiveCards : public QWidget {
public:
    explicit AdaptiveCards(QWidget *parent=nullptr):QWidget(parent),grid_(new QGridLayout(this)) {
        grid_->setContentsMargins(0,0,0,0);grid_->setSpacing(12);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Maximum);
    }
    void addCard(QWidget *card){cards_.append(card);reflow();}
protected:
    void resizeEvent(QResizeEvent *event)override{QWidget::resizeEvent(event);reflow();}
private:
    void reflow(){const int columns=width()>=920?2:1;if(columns==columns_&&placed_==cards_.size())return;
        columns_=columns;placed_=cards_.size();
        while(auto *item=grid_->takeAt(0))delete item;
        for(int i=0;i<cards_.size();++i)grid_->addWidget(cards_[i],i/columns,i%columns,Qt::AlignTop);
        grid_->setColumnStretch(0,1);grid_->setColumnStretch(1,columns==2?1:0);
    }
    QGridLayout *grid_;QVector<QWidget *>cards_;int columns_=0,placed_=0;
};
}
