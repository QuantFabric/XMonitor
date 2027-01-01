#include "PackMessage.hpp"

#include "MarketWidget.h"

#include <QDateTime>
#include <QTime>

namespace
{
const qint64 MillisecondsPerDay = 24LL * 60 * 60 * 1000;

bool ParseMarketTime(const Message::TFutureMarketData& data, qint64& timeOfDayMilliseconds)
{
    if(data.MillSec < 0 || data.MillSec > 999)
    {
        return false;
    }

    const int length = qstrnlen(data.UpdateTime, sizeof(data.UpdateTime));
    const QString updateTime = QString::fromLatin1(data.UpdateTime, length).trimmed();
    const QTime time = QTime::fromString(updateTime, QStringLiteral("HH:mm:ss"));
    if(!time.isValid())
    {
        return false;
    }

    timeOfDayMilliseconds = (static_cast<qint64>(time.hour()) * 60 * 60
                             + static_cast<qint64>(time.minute()) * 60
                             + time.second()) * 1000
                            + data.MillSec;
    return true;
}

double MarketTimeKey(qint64 timeOffsetMilliseconds, qint64 timeOfDayMilliseconds)
{
    // A synthetic UTC date lets QCPAxisTickerDateTime format time-of-day ticks
    // without depending on the workstation time zone.
    static const double baseSeconds = QDateTime(QDate(2000, 1, 1), QTime(0, 0), Qt::UTC).toMSecsSinceEpoch() / 1000.0;
    return baseSeconds + (timeOffsetMilliseconds + timeOfDayMilliseconds) / 1000.0;
}
} // namespace

MarketWidget::MarketWidget(QWidget *parent) : FinTechUI::TabPageWidget(parent)
{
    InitFilterWidget();
    InitMarketTableView();
    InitKCustomPlot();

    QSplitter* RightSplitter = new QSplitter(Qt::Vertical);
    RightSplitter->addWidget(m_MarketTableView);
    RightSplitter->addWidget(m_KCustomPlot);
    RightSplitter->setStretchFactor(0, 2);
    RightSplitter->setStretchFactor(1, 1);
    RightSplitter->setCollapsible(1, true);
    RightSplitter->setSizes(QList<int>() << 600 << 300);

    m_Splitter = new QSplitter(Qt::Horizontal);
    m_Splitter->addWidget(m_FilterWidget);
    m_Splitter->addWidget(RightSplitter);
    m_Splitter->setStretchFactor(0, 2);
    m_Splitter->setStretchFactor(1, 14);
    m_Splitter->setCollapsible(0, true);

    QVBoxLayout* layout = new QVBoxLayout;
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_Splitter);
    setLayout(layout);

    connect(m_MarketTableView, SIGNAL(clicked(const QModelIndex&)), this, SLOT(OnClicked(const QModelIndex&)));
    connect(m_FilterWidget, &FinTechUI::FilterWidget::FilterChanged, this, &MarketWidget::OnFilterTable, Qt::UniqueConnection);

    // Timer
    m_ReplotTimer = startTimer(500, Qt::PreciseTimer);
}

void MarketWidget::InitFilterWidget()
{
    m_FilterWidget = new FinTechUI::FilterWidget;
    m_FilterWidget->SetHeaderLabels(QStringList() << "Colo" << "Ticker");
    m_FilterWidget->SetColumnWidth("Colo", 70);
    m_FilterWidget->SetColumnWidth("Ticker", 90);
}

void MarketWidget::InitMarketTableView()
{
    QStringList headerData;
    headerData << "Colo" << "Exchange" << "Ticker" << "MarketTime" << "LastPrice" << "Volume" << "Change" << "Chg" << "PreSettPrice" << "PreClosePrice"
               << "BidPrice1" << "BidVolume1" << "AskPrice1" << "AskVolume1" << "OpenPrice" << "HighestPrice" 
               << "LowestPrice" << "UpperLimitPrice" << "LowerLimitPrice" << "UpdateTime";
    m_MarketTableView = new QTableView;
    m_MarketTableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_MarketTableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_MarketTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_MarketTableView->setSortingEnabled(true);
    m_MarketTableView->horizontalHeader()->setStretchLastSection(true);
    m_MarketTableView->verticalHeader()->hide();
    m_MarketTableModel = new FinTechUI::XTableModel;
    m_MarketProxyModel = new FinTechUI::XSortFilterProxyModel;
    m_MarketProxyModel->setDynamicSortFilter(true);
    m_MarketTableModel->setHeaderLabels(headerData);
    m_MarketProxyModel->setSourceModel(m_MarketTableModel);
    m_MarketTableView->setModel(m_MarketProxyModel);
    m_MarketTableView->sortByColumn(2, Qt::AscendingOrder);
    
    int column = 0;
    m_MarketTableView->setColumnWidth(column++, 80);
    m_MarketTableView->setColumnWidth(column++, 80);
    m_MarketTableView->setColumnWidth(column++, 80);
    m_MarketTableView->setColumnWidth(column++, 120);
    m_MarketTableView->setColumnWidth(column++, 90);
    m_MarketTableView->setColumnWidth(column++, 70);
    m_MarketTableView->setColumnWidth(column++, 70);
    m_MarketTableView->setColumnWidth(column++, 70);
    m_MarketTableView->setColumnWidth(column++, 80);
    m_MarketTableView->setColumnWidth(column++, 90);
    m_MarketTableView->setColumnWidth(column++, 90);
    m_MarketTableView->setColumnWidth(column++, 90);
    m_MarketTableView->setColumnWidth(column++, 80);
    m_MarketTableView->setColumnWidth(column++, 90);
    m_MarketTableView->setColumnWidth(column++, 80);
    m_MarketTableView->setColumnWidth(column++, 90);
    m_MarketTableView->setColumnWidth(column++, 90);
    m_MarketTableView->setColumnWidth(column++, 110);
    m_MarketTableView->setColumnWidth(column++, 110);
    m_MarketTableView->setColumnWidth(column++, 120);
}

void MarketWidget::InitKCustomPlot()
{
    m_KCustomPlot = new QCustomPlot();
    m_KCustomPlot->addGraph();
    QLinearGradient plotGradient;
    plotGradient.setStart(0, 0);
    plotGradient.setFinalStop(0, 0);
    m_KCustomPlot->setBackground(plotGradient); // 设置QCustomPlot背景颜色
    m_KCustomPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables); // 交互模式设置
    // line
    m_KCustomPlot->graph(0)->setPen(QPen(Qt::green, 0.8, Qt::SolidLine));
    m_KCustomPlot->graph(0)->setLineStyle((QCPGraph::LineStyle::lsLine));
    // axis
    // m_KCustomPlot->xAxis->setLabel("Tick");
    // m_KCustomPlot->yAxis->setLabel("Price");
    m_KCustomPlot->legend->setVisible(false);
    m_KCustomPlot->xAxis->setBasePen(QPen(Qt::white, 1));  // 轴线画笔
    m_KCustomPlot->xAxis->setTickPen(QPen(Qt::white, 1));  // 轴刻度线画笔
    m_KCustomPlot->xAxis->setSubTickPen(QPen(Qt::white, 1)); // 轴子刻度线画笔
    QSharedPointer<QCPAxisTickerDateTime> timeTicker(new QCPAxisTickerDateTime);
    timeTicker->setDateTimeSpec(Qt::UTC);
    timeTicker->setDateTimeFormat(QStringLiteral("HH:mm:ss.zzz"));
    m_KCustomPlot->xAxis->setTicker(timeTicker);
    m_KCustomPlot->xAxis->setTickLabelColor(Qt::white);  // 轴刻度文字颜色
    m_KCustomPlot->xAxis->setLabelColor(Qt::white);   // 轴标签颜色
    m_KCustomPlot->yAxis->setBasePen(QPen(Qt::white, 1));  // 轴线画笔
    m_KCustomPlot->yAxis->setTickPen(QPen(Qt::white, 1));  // 轴刻度线画笔
    m_KCustomPlot->yAxis->setSubTickPen(QPen(Qt::white, 1)); // 轴子刻度线画笔
    m_KCustomPlot->yAxis->setTickLabelColor(Qt::white);  // 轴刻度文字颜色
    m_KCustomPlot->yAxis->setLabelColor(Qt::white);   // 轴标签颜色
    // QCPAxisRect BackGround Color
    QLinearGradient axisRectGradient;
    axisRectGradient.setStart(0, 0);
    axisRectGradient.setFinalStop(0, 350);
    axisRectGradient.setColorAt(0, QColor(80, 80, 80));
    axisRectGradient.setColorAt(1, QColor(30, 30, 30));
    m_KCustomPlot->axisRect()->setBackground(axisRectGradient);
    m_KCustomPlot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
    // Grid
    m_KCustomPlot->xAxis->grid()->setPen(QPen(QColor(140, 140, 140), 1, Qt::SolidLine));
    m_KCustomPlot->yAxis->grid()->setPen(QPen(QColor(140, 140, 140), 1, Qt::SolidLine));
    m_KCustomPlot->xAxis->grid()->setSubGridPen(QPen(QColor(80, 80, 80), 1, Qt::SolidLine));
    m_KCustomPlot->yAxis->grid()->setSubGridPen(QPen(QColor(80, 80, 80), 1, Qt::SolidLine));
    m_KCustomPlot->xAxis->grid()->setSubGridVisible(true);
    m_KCustomPlot->yAxis->grid()->setSubGridVisible(true);
    // Title
    m_KCustomPlot->plotLayout()->insertRow(0);
    m_TextElement = new QCPTextElement(m_KCustomPlot, "", QFont("sans", 8, QFont::Bold));
    m_TextElement->setTextColor(Qt::white);
    m_TextElement->setMargins(QMargins(0, 0, 0, 0));      // 边距设置
    m_TextElement->setLayer("legend");
    m_KCustomPlot->plotLayout()->addElement(0, 0, m_TextElement);
    m_KCustomPlot->setContentsMargins(0, 0, 0, 0);
    m_KCustomPlot->plotLayout()->setRowSpacing(0);
}

void MarketWidget::UpdateFutureData(const Message::PackMessage& data)
{
    QString Colo = data.FutureMarketData.Colo;
    QString Ticker = data.FutureMarketData.Ticker;
    if(Ticker.isEmpty())
    {
        return;
    }
    QString Key = Colo + ":" + Ticker;
    if(m_ColoTickerModelRowMap.contains(Key))
    {
        UpdateRow(Colo, data.FutureMarketData);
    }
    else
    {
        AppendRow(Colo, data.FutureMarketData);
    }
}


void MarketWidget::AppendRow(QString Colo, const Message::TFutureMarketData& data)
{
    FinTechUI::XTableModelRow* ModelRow = new FinTechUI::XTableModelRow;
    FinTechUI::XTableModelItem* ColoItem = new FinTechUI::XTableModelItem(Colo);
    ModelRow->push_back(ColoItem);
    FinTechUI::XTableModelItem* ExchangeIDItem = new FinTechUI::XTableModelItem(data.ExchangeID);
    ModelRow->push_back(ExchangeIDItem);
    FinTechUI::XTableModelItem* TickerItem = new FinTechUI::XTableModelItem(data.Ticker);
    ModelRow->push_back(TickerItem);
    char buffer[32] = {0};
    sprintf(buffer, "%s.%03d000", data.UpdateTime, data.MillSec);
    FinTechUI::XTableModelItem* MarketTimeItem = new FinTechUI::XTableModelItem(buffer);
    ModelRow->push_back(MarketTimeItem);
    sprintf(buffer, "%.3f", data.LastPrice);
    FinTechUI::XTableModelItem* LastPricetem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(LastPricetem);
    FinTechUI::XTableModelItem* VolumeItem = new FinTechUI::XTableModelItem(data.Volume, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(VolumeItem);

    FinTechUI::XTableModelItem* ChangeItem = new FinTechUI::XTableModelItem(data.LastPrice - data.PreSettlementPrice, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(ChangeItem);
    sprintf(buffer, "%.2f%%", (data.LastPrice - data.PreSettlementPrice) / data.PreSettlementPrice * 100);
    FinTechUI::XTableModelItem* ChgItem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    if(data.LastPrice - data.PreSettlementPrice > 0)
    {
        ChgItem->setForeground(Qt::red);
    }
    else
    {
        ChgItem->setForeground(Qt::green);
    }
    ModelRow->push_back(ChgItem);
    FinTechUI::XTableModelItem* PreSettlementPriceItem = new FinTechUI::XTableModelItem(data.PreSettlementPrice, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(PreSettlementPriceItem);
    FinTechUI::XTableModelItem* PreClosePriceItem = new FinTechUI::XTableModelItem(data.PreClosePrice, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(PreClosePriceItem);

    sprintf(buffer, "%.3f", data.BidPrice1);
    FinTechUI::XTableModelItem* BidPrice1tem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(BidPrice1tem);
    FinTechUI::XTableModelItem* BidVolume1tem = new FinTechUI::XTableModelItem(data.BidVolume1, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(BidVolume1tem);
    sprintf(buffer, "%.3f", data.AskPrice1);
    FinTechUI::XTableModelItem* AskPrice1tem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(AskPrice1tem);
    FinTechUI::XTableModelItem* AskVolume1tem = new FinTechUI::XTableModelItem(data.AskVolume1, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(AskVolume1tem);
    sprintf(buffer, "%.3f", data.OpenPrice);
    FinTechUI::XTableModelItem* OpenPricetem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(OpenPricetem);
    sprintf(buffer, "%.3f", data.HighPrice);
    FinTechUI::XTableModelItem* HighestPricetem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(HighestPricetem);
    sprintf(buffer, "%.3f", data.LowPrice);
    FinTechUI::XTableModelItem* LowestPricetem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(LowestPricetem);
    sprintf(buffer, "%.3f", data.UpperLimitPrice);
    FinTechUI::XTableModelItem* UpperLimitPricetem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(UpperLimitPricetem);
    sprintf(buffer, "%.3f", data.LowerLimitPrice);
    FinTechUI::XTableModelItem* LowerLimitPricetem = new FinTechUI::XTableModelItem(buffer, Qt::AlignRight | Qt::AlignVCenter);
    ModelRow->push_back(LowerLimitPricetem);
    FinTechUI::XTableModelItem* UpdateTimetem = new FinTechUI::XTableModelItem(data.RecvMarketTime + 11, Qt::AlignLeft | Qt::AlignVCenter);
    ModelRow->push_back(UpdateTimetem);

    FinTechUI::XTableModel::setRowBackgroundColor(ModelRow, QColor("#00CED1"));
    m_MarketTableModel->appendRow(ModelRow);
    QString Ticker = data.Ticker;
    QString Key = Colo + ":" + Ticker;
    m_ColoTickerModelRowMap[Key] = ModelRow;

    bool ok = false;
    QStringList& Tickers = m_ColoTickerSetMap[Colo];
    if(!Tickers.contains(data.Ticker))
    {
        Tickers.append(data.Ticker);
        ok = true;
    }
    if(ok)
    {
        QVector<QMap<QString, QStringList>> data;
        data.append(m_ColoTickerSetMap);
        m_FilterWidget->SetDataRelationMap(data);
    }
}

void MarketWidget::UpdateRow(QString Colo, const Message::TFutureMarketData& data)
{
    QString Ticker = data.Ticker;
    QString Key = Colo + ":" + Ticker;
    FinTechUI::XTableModelRow* ModelRow = m_ColoTickerModelRowMap[Key];
    char buffer[32] = {0};
    sprintf(buffer, "%s.%03d000", data.UpdateTime, data.MillSec);
    (*ModelRow)[3]->setText(buffer);
    sprintf(buffer, "%.3f", data.LastPrice);
    (*ModelRow)[4]->setText(buffer);
    (*ModelRow)[5]->setText(data.Volume);
    (*ModelRow)[6]->setText(data.LastPrice - data.PreSettlementPrice);
    sprintf(buffer, "%.2f%%", (data.LastPrice - data.PreSettlementPrice) / data.PreSettlementPrice * 100);
    (*ModelRow)[7]->setText(buffer);
    if(data.LastPrice - data.PreSettlementPrice > 0)
    {
        (*ModelRow)[7]->setForeground(Qt::red);
    }
    else
    {
        (*ModelRow)[7]->setForeground(Qt::green);
    }
    sprintf(buffer, "%.3f", data.BidPrice1);
    (*ModelRow)[10]->setText(buffer);
    (*ModelRow)[11]->setText(data.BidVolume1);
    sprintf(buffer, "%.3f", data.AskPrice1);
    (*ModelRow)[12]->setText(buffer);
    (*ModelRow)[13]->setText(data.AskVolume1);
    sprintf(buffer, "%.3f", data.HighPrice);
    (*ModelRow)[15]->setText(buffer);
    sprintf(buffer, "%.3f", data.LowPrice);
    (*ModelRow)[16]->setText(buffer);
    (*ModelRow)[19]->setText(data.RecvMarketTime + 11);

    m_MarketTableModel->updateRow(ModelRow);
}

void MarketWidget::OnReceivedFutureData(const QList<Message::PackMessage>& items)
{
    for(int i = 0; i < items.size(); i++)
    {
        UpdateFutureData(items.at(i));
        FMTLOG(fmtlog::INF, "MarketWidget::OnReceivedFutureData Ticker:{}", items.at(i).FutureMarketData.Ticker);
        QString Colo = items.at(i).FutureMarketData.Colo;
        QString Ticker = items.at(i).FutureMarketData.Ticker;
        QString Key = Colo + ":" + Ticker;
        m_ColoTickerMarketDataMap[Key] = items.at(i).FutureMarketData;

        qint64 timeOfDayMilliseconds = 0;
        if(!ParseMarketTime(items.at(i).FutureMarketData, timeOfDayMilliseconds))
        {
            continue;
        }

        qint64& timeOffsetMilliseconds = m_ColoTickerTimeOffsetMap[Key];
        const auto lastTimeIt = m_ColoTickerLastTimeOfDayMap.find(Key);
        if(lastTimeIt != m_ColoTickerLastTimeOfDayMap.end() && timeOfDayMilliseconds < lastTimeIt.value())
        {
            timeOffsetMilliseconds += MillisecondsPerDay;
        }
        m_ColoTickerLastTimeOfDayMap[Key] = timeOfDayMilliseconds;

        QVector<double>& Ticks = m_ColoTickerTickMap[Key];
        Ticks.append(MarketTimeKey(timeOffsetMilliseconds, timeOfDayMilliseconds));
        QVector<double>& Prices = m_ColoTickerPriceMap[Key];
        Prices.append(items.at(i).FutureMarketData.LastPrice);
    }
}

void MarketWidget::OnFilterTable(const QVector<QStringList>& filter)
{
    QStringList ColoFilter = filter.at(0);
    QStringList TickerFilter = filter.at(1);
    QMap<int, QStringList> FilterMap;
    FilterMap[0] = ColoFilter;
    FilterMap[2] = TickerFilter;
    m_MarketProxyModel->setRowFilter(FilterMap);
    m_MarketProxyModel->resetFilter();
}

void MarketWidget::OnClicked(const QModelIndex& index)
{
    int row = index.row();
    QString Colo = m_MarketProxyModel->index(row, 0).data().toString();
    QString Ticker = m_MarketProxyModel->index(row, 2).data().toString();
    m_TextElement->setText(Ticker);
    RefreshKCustomPlot(Colo, Ticker);
}

void MarketWidget::timerEvent(QTimerEvent *event)
{
    // Replot every 200ms
    if(event->timerId() == m_ReplotTimer)
    {
        int row = m_MarketTableView->currentIndex().row();
        if(row < 0)
        {
            row = 0;
        }
        QString Colo = m_MarketProxyModel->index(row, 0).data().toString();
        QString Ticker = m_MarketProxyModel->index(row, 2).data().toString();
        m_TextElement->setText(Ticker);

        RefreshKCustomPlot(Colo, Ticker);
    }
}

void MarketWidget::RefreshKCustomPlot(const QString& Colo, const QString& Ticker)
{
    const QString Key = Colo + ":" + Ticker;
    const auto ticksIt = m_ColoTickerTickMap.constFind(Key);
    const auto pricesIt = m_ColoTickerPriceMap.constFind(Key);
    const bool hasData = ticksIt != m_ColoTickerTickMap.constEnd()
                         && pricesIt != m_ColoTickerPriceMap.constEnd()
                         && !ticksIt.value().isEmpty()
                         && ticksIt.value().size() == pricesIt.value().size();

    if(!hasData)
    {
        m_KCustomPlot->graph(0)->setData(QVector<double>(), QVector<double>());
        m_KCustomPlot->xAxis->setRange(MarketTimeKey(0, 0), 1.0);
        m_KCustomPlot->replot(QCustomPlot::rpQueuedReplot);
        return;
    }

    const QVector<double>& ticks = ticksIt.value();
    const QVector<double>& prices = pricesIt.value();
    double minimumTime = ticks.first();
    double maximumTime = ticks.first();
    for(int i = 1; i < ticks.size(); ++i)
    {
        minimumTime = qMin(minimumTime, ticks.at(i));
        maximumTime = qMax(maximumTime, ticks.at(i));
    }
    if(minimumTime == maximumTime)
    {
        maximumTime += 0.001;
    }

    m_KCustomPlot->graph(0)->setData(ticks, prices);
    m_KCustomPlot->xAxis->setRange(minimumTime, maximumTime);

    const auto marketDataIt = m_ColoTickerMarketDataMap.constFind(Key);
    if(marketDataIt != m_ColoTickerMarketDataMap.constEnd())
    {
        const Message::TFutureMarketData& data = marketDataIt.value();
        m_KCustomPlot->yAxis->setRange(data.LowPrice - 10, data.HighPrice + 10);
    }
    m_KCustomPlot->replot(QCustomPlot::rpQueuedReplot);
}
