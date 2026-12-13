#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariantMap>

namespace halo::app {

/// A list of entries (maps) that keeps each row's identity across updates,
/// so a view built on it keeps its delegates: a card being pressed, hovered
/// or showing a menu is not destroyed and rebuilt because its progress moved.
/// Rows are told apart by the value under `key`, which must be unique.
/// Delegates read the entry through the `entry` role. GUI thread only.
class EntryListModel : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)

public:
    enum Role { EntryRole = Qt::UserRole + 1 };

    explicit EntryListModel(QString key, QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int count() const { return static_cast<int>(rows_.size()); }

    /// Makes the list `entries`: rows whose key is gone are removed, new ones
    /// inserted, moved ones moved, and a row whose entry changed is only
    /// reported as changed.
    void setEntries(const QVariantList& entries);

signals:
    void countChanged();

private:
    [[nodiscard]] QString keyOf(const QVariantMap& entry) const;

    QString key_;
    QList<QVariantMap> rows_;
};

}  // namespace halo::app
