#pragma once
#include "../event.h"
#include <QAbstractTableModel>
#include <QList>
#include <QStringList>
#include <deque>

namespace smartflow::log
{
// "Debug", "Info", "Warning", "Error" or "Fatal", as the table and the level filter show it.
QLatin1StringView levelTitle(Level level);

/// @brief A table of the newest events.
class LogModel : public QAbstractTableModel
{
    Q_OBJECT
  public:
    static constexpr int rowLimit{2000};

    // The title adds a column before the message. It shows the value that Event::fields has for the key.
    explicit LogModel(QObject* parent = nullptr, const QString& fieldTitle = {}, QString fieldKey = {});

    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    const Event& eventAt(int row) const;
    // Call this on the thread of the model. It drops the oldest rows above the limit and sets Event::sequence to
    // the order of arrival.
    void append(QList<Event> batch);

  public slots:
    void clear();

  protected:
    quint64 nextSequence() const;
    // For a subclass that learns a value later. It emits dataChanged() itself.
    Event& changeEvent(int row);

  private:
    QStringList headers;
    QString fieldKey;
    std::deque<Event> events;
    quint64 sequence{1};
};
} // namespace smartflow::log
