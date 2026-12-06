#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>

namespace halo::core {

/// Paging a catalog past its first page. Add-ons serve a catalog a page at a
/// time (Cinemeta about 50 titles), and the next page is asked for with the
/// `skip` extra: how many titles the add-on has handed over so far. Only a
/// catalog that declares `skip` takes it; any other is one page. The same
/// rules as the retired Tauri client's `src/browse/catalogPaging.ts`.

/// Where a "See all" grid gets more titles, and how many the add-on has sent.
struct CatalogPaging {
    QString addonId;
    QString type;
    QString id;
    /// The extras the shelf asked with (a language genre), kept on every page.
    QMap<QString, QString> extra;
    /// The first page as the add-on sent it, before the shelf filtered
    /// anything: the offset is the add-on's count, not the grid's, and a
    /// repeat of this page is how an add-on that ignores `skip` is caught.
    QJsonArray firstPage;
};

/// Whether a manifest catalog declares `skip`, in either manifest form.
[[nodiscard]] bool supportsSkip(const QJsonObject& manifestCatalog);

/// The titles a new page adds to those shown: unseen ones the grid's filter
/// keeps, in the add-on's order.
[[nodiscard]] QJsonArray newTitles(const QJsonArray& shown, const QJsonArray& page,
                                   const std::function<bool(const QJsonObject&)>& keep);

/// Whether to ask for another page after this one. An empty page is the end.
/// So is a page of nothing but titles already received: an add-on that
/// ignores `skip` answers every page with the first, and that must stop the
/// paging rather than loop.
[[nodiscard]] bool hasMorePages(const QJsonArray& received, const QJsonArray& page);

/// The languages a catalog can be asked for, when it is a language catalog: an
/// optional `genre` extra whose options are language names (TMDB's
/// "Language" row). Empty for every other catalog. Whether it is one is told by
/// at least five of its options being languages the app knows.
[[nodiscard]] QStringList languageChoices(const QJsonObject& manifestCatalog);

/// The extras a Home catalog is asked with: the account's chosen language for
/// a language catalog that offers it, nothing otherwise, so the catalog falls
/// back to its own default.
[[nodiscard]] QMap<QString, QString> catalogExtra(const QJsonObject& manifestCatalog,
                                                  const QString& preferred);

}  // namespace halo::core
