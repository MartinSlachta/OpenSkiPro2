#include "Pl2Exporter.h"

#include "EventDb.h"
#include "core/Event.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QVariant>

namespace {

QString tr(const char* s)
{
    return QCoreApplication::translate("Pl2Exporter", s);
}

QString bibList(const QVector<int>& bibs)
{
    constexpr int kShown = 20;
    QStringList parts;
    for (int i = 0; i < bibs.size() && i < kShown; ++i)
        parts << QString::number(bibs.at(i));
    QString s = parts.join(QStringLiteral(", "));
    if (bibs.size() > kShown)
        s += QStringLiteral(", ... (+%1)").arg(bibs.size() - kShown);
    return s;
}

} // namespace

QVector<int> Pl2Exporter::unprocessedBibs(const Event& ev, int r)
{
    QVector<int> out;
    if (r < 1 || r > ev.runCount())
        return out;
    const RunData& run = ev.run(r);
    for (const StartEntry& s : run.startList) {
        if (s.bib <= 0 || ev.isForerunner(s.bib) || out.contains(s.bib))
            continue;
        if (run.info(s.bib).status == ResultStatus::NotProcessed)
            out << s.bib;
    }
    return out;
}

QStringList Pl2Exporter::unprocessedWarnings(const Event& ev)
{
    QStringList out;
    for (int r = 1; r <= ev.runCount(); ++r) {
        const QVector<int> bibs = unprocessedBibs(ev, r);
        if (!bibs.isEmpty())
            out << tr("Run %1: %2 competitors of the start list without a result or a status (%3).")
                       .arg(r)
                       .arg(bibs.size())
                       .arg(bibList(bibs));
        else if (ev.run(r).startList.isEmpty())
            out << tr("Run %1 has no start list.").arg(r);
    }
    return out;
}

QStringList Pl2Exporter::privateParamKeys()
{
    QStringList keys{ QStringLiteral("general.publishToken") };
    for (int i = 1; i <= 8; ++i)
        keys << QStringLiteral("print.logo%1.path").arg(i);
    return keys;
}

QString Pl2Exporter::defaultFileName(const QString& eventPath, const QDateTime& now)
{
    QString base = QFileInfo(eventPath).completeBaseName();
    if (base.isEmpty())
        base = QStringLiteral("Event");
    return QStringLiteral("%1-pl2-%2.osp").arg(base, now.toString(QStringLiteral("yyyyMMdd-HHmm")));
}

bool Pl2Exporter::write(const Event& ev, const QString& target, Report* report, QString* error, const QDateTime& now)
{
    if (!ev.isOpen()) {
        if (error)
            *error = tr("No event is open.");
        return false;
    }
    if (QFileInfo(target).absoluteFilePath() == QFileInfo(ev.path()).absoluteFilePath()) {
        if (error)
            *error = tr("Choose another file than the event itself.");
        return false;
    }
    if (QFileInfo::exists(target) && !QFile::remove(target)) {
        if (error)
            *error = tr("Cannot replace %1").arg(target);
        return false;
    }
    QString err;
    if (!ev.exportCopy(target, &err)) {
        QFile::remove(target);
        if (error)
            *error = tr("Cannot write %1: %2").arg(target, err);
        return false;
    }

    QStringList sql;
    QList<QVariantList> binds;
    const QString stamp = now.toOffsetFromUtc(now.offsetFromUtc()).toString(Qt::ISODate);
    sql << QStringLiteral("INSERT OR REPLACE INTO meta(key, value) VALUES('exported_at', ?)");
    binds << QVariantList{ stamp };
    sql << QStringLiteral("INSERT OR REPLACE INTO meta(key, value) VALUES('exported_by', ?)");
    binds << QVariantList{ QStringLiteral("OpenSkiPro2 " OSP_VERSION) };
    for (const QString& k : privateParamKeys()) {
        sql << QStringLiteral("DELETE FROM params WHERE key = ?");
        binds << QVariantList{ k };
    }
    if (!EventDb::editFile(target, sql, binds, &err)) {
        QFile::remove(target);
        if (error)
            *error = tr("Cannot write %1: %2").arg(target, err);
        return false;
    }

    // read back: the copy must open as an event with the same identity
    {
        EventDb check;
        QString cerr;
        const bool ok = check.open(target, false, &cerr) && check.meta(QStringLiteral("event_uuid")) == ev.eventUuid();
        check.close();
        if (!ok) {
            QFile::remove(target);
            if (error)
                *error = tr("The copy %1 could not be checked: %2").arg(target, cerr);
            return false;
        }
    }

    if (report) {
        *report = Report();
        report->competitors = ev.competitors().size();
        for (int r = 1; r <= ev.runCount(); ++r) {
            RunReport rr;
            const RunData& run = ev.run(r);
            for (const StartEntry& s : run.startList)
                if (s.bib > 0 && !ev.isForerunner(s.bib))
                    ++rr.startList;
            for (auto it = run.infos.constBegin(); it != run.infos.constEnd(); ++it)
                if (!ev.isForerunner(it.key()) && it->status != ResultStatus::NotProcessed)
                    ++rr.results;
            rr.unprocessed = unprocessedBibs(ev, r);
            report->runs << rr;
        }
        report->warnings = unprocessedWarnings(ev);
        if (ev.runCount() > 2)
            report->warnings << tr("pl2 takes at most 2 runs, this event has %1.").arg(ev.runCount());
    }
    return true;
}
