#include "models/EntryListModel.h"

#include <QSet>

#include <utility>

namespace halo::app {

EntryListModel::EntryListModel(QString key, QObject* parent)
    : QAbstractListModel(parent), key_(std::move(key)) {}

int EntryListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant EntryListModel::data(const QModelIndex& index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid) ||
        role != EntryRole) {
        return {};
    }
    return rows_.at(index.row());
}

QHash<int, QByteArray> EntryListModel::roleNames() const {
    return {{EntryRole, QByteArrayLiteral("entry")}};
}

QString EntryListModel::keyOf(const QVariantMap& entry) const {
    return entry.value(key_).toString();
}

void EntryListModel::setEntries(const QVariantList& entries) {
    const int before = count();
    QList<QVariantMap> next;
    next.reserve(entries.size());
    QSet<QString> nextKeys;
    for (const QVariant& entry : entries) {
        next.append(entry.toMap());
        nextKeys.insert(keyOf(next.back()));
    }
    // Rows that are gone, from the end so the indexes still hold.
    for (qsizetype row = rows_.size() - 1; row >= 0; --row) {
        if (!nextKeys.contains(keyOf(rows_.at(row)))) {
            const int at = static_cast<int>(row);
            beginRemoveRows(QModelIndex(), at, at);
            rows_.removeAt(row);
            endRemoveRows();
        }
    }
    // Then position by position: the row already there, one moved up from
    // further down, or a new one.
    for (qsizetype position = 0; position < next.size(); ++position) {
        const QString key = keyOf(next.at(position));
        const int at = static_cast<int>(position);
        if (position >= rows_.size() || keyOf(rows_.at(position)) != key) {
            qsizetype found = -1;
            for (qsizetype later = position + 1; later < rows_.size(); ++later) {
                if (keyOf(rows_.at(later)) == key) {
                    found = later;
                    break;
                }
            }
            if (found < 0) {
                beginInsertRows(QModelIndex(), at, at);
                rows_.insert(position, next.at(position));
                endInsertRows();
                continue;
            }
            const int from = static_cast<int>(found);
            beginMoveRows(QModelIndex(), from, from, QModelIndex(), at);
            rows_.move(found, position);
            endMoveRows();
        }
        if (rows_.at(position) != next.at(position)) {
            rows_[position] = next.at(position);
            const QModelIndex changed = index(at);
            emit dataChanged(changed, changed, {EntryRole});
        }
    }
    if (count() != before) {
        emit countChanged();
    }
}

}  // namespace halo::app
