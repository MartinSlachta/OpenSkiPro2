#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

class Event;

// "Export for pl2": a consistent copy of the open event (*.osp) for the upload into
// pl2.slachta.sk (Pohar Liptova), see docs/pl2-import-design.md and docs/osp-contract.md.
//
// The copy is made with VACUUM INTO (consistent also during the timing). In the copy:
// meta.exported_at / meta.exported_by are set, the publish token and the local paths of
// the logos are removed (the file is archived on the server). The open event is not changed.
class Pl2Exporter {
public:
    struct RunReport {
        int startList = 0;          // start list entries (without forerunners)
        int results = 0;            // competitors with a result or a status
        QVector<int> unprocessed;   // start list entries without a result
    };

    struct Report {
        int competitors = 0;
        QVector<RunReport> runs;
        QStringList warnings;
    };

    // Bibs of the start list of run r (forerunners left out) without a result or a status.
    static QVector<int> unprocessedBibs(const Event& ev, int r);
    // Warnings about runs with unprocessed competitors (also used by the SkiAlp Pro export).
    static QStringList unprocessedWarnings(const Event& ev);

    static bool write(const Event& ev, const QString& target, Report* report, QString* error,
                      const QDateTime& now = QDateTime::currentDateTime());

    // Default file name: "Event008-pl2-20261122-0930.osp" (eventPath = path of the .osp file)
    static QString defaultFileName(const QString& eventPath, const QDateTime& now);

    // Parameters left out of the copy (secrets and local paths).
    static QStringList privateParamKeys();
};
