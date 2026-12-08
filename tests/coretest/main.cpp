// ViviaMeals – Test des Kerns (ohne Fenster)
//   coretest            alle Prüfungen, Ausgabe der importierten Beispielrezepte
#include "foodcsv.h"
#include "foodtable.h"
#include "importers.h"
#include "latexexport.h"
#include "ingredientparser.h"
#include "nutrition.h"
#include "markup.h"
#include "season.h"
#include "ambrosia.h"
#include "barcode.h"
#include "webrecipe.h"
#include "dbcheck.h"
#include "license.h"
#include "basenfasten.h"
#include "websiteexport.h"
#include "kitchenglossary.h"
#include <QPainter>
#include <QTransform>
#include "jetdb.h"
#include "recipedb.h"
#include "textcodec.h"
#include "units.h"
#include "recipehtml.h"
#include "umlauts.h"
#include "mealplanner.h"
#include "coaching.h"
#include "diary.h"
#include "odtexport.h"
#include "mealtypes.h"
#include "deepl.h"
#include "glossary.h"
#include "ocr.h"
#include "recipescan.h"
#include "escl.h"
#include "duplicates.h"
#include "recipepackage.h"
#include "openfoodfacts.h"
#include "sync.h"
#include "menu.h"
#include "menuexport.h"
#include "syncserver.h"

#include <QGuiApplication>
#include <QPainter>
#include <QFont>
#include <QRandomGenerator>
#include <QBuffer>
#include <QImage>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QElapsedTimer>
#include <QTimer>
#include <QEventLoop>
#include <QTcpSocket>
#include <QProcess>
#include <QThread>
#include <QStandardPaths>
#include <QJsonArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <QJsonObject>
#include <QTextStream>
#include <cmath>
#include <memory>

static int g_fail = 0;
static QTextStream out(stdout);

#define CHECK(cond, msg)                                                         \
    do {                                                                         \
        if (!(cond)) {                                                           \
            ++g_fail;                                                            \
            out << "FEHLER: " << msg << "  [" #cond "]\n";                       \
        }                                                                        \
    } while (0)

static void line(const QString &l, const IngredientParser::Options &o, double amount, const QString &unit, const QString &name)
{
    const Ingredient i = IngredientParser::parseLine(l, o);
    out << QStringLiteral("  %1  →  [%2|%3|%4|%5] food=%6\n").arg(l, Fmt::number(i.amount, 2), i.unit, i.name, i.note,
                                                              FoodTable::instance().match(i.name) ? FoodTable::instance().match(i.name)->key : QStringLiteral("-"));
    CHECK(std::fabs(i.amount - amount) < 0.6, l + " Menge " + QString::number(i.amount));
    CHECK(i.unit == unit, l + " Einheit " + i.unit);
    if (!name.isEmpty()) CHECK(i.name == name, l + " Name " + i.name);
}

int main(int argc, char **argv)
{
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ViviaMealsTest"));
    // coretest --scan <bild>: Fotoerkennung, Texterkennung, Aufteilung anzeigen
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--scan")) {
        QImage img = RecipeScan::normalize(QImage(QString::fromLocal8Bit(argv[2])));
        const QList<QRect> photos = RecipeScan::findPhotos(img);
        for (const QRect &r : photos) out << "Foto: " << r.x() << "," << r.y() << " " << r.width() << "x" << r.height() << "\n";
        QList<Ocr::Line> lines;
        QString err;
        if (!Ocr::recognize(RecipeScan::blank(img, photos), Ocr::findTesseract(), QStringLiteral("deu+eng"), &lines, &err)) {
            out << err << "\n";
            return 1;
        }
        out << "--- Text ---\n" << Ocr::plainText(lines) << "\n";
        const RecipeScan::Parts p = RecipeScan::split(lines);
        out << "--- Titel: " << p.text.title << "\n--- Portionen: " << p.text.yield << "  Zeit: " << p.prepMinutes
            << "\n--- Zutaten:\n  " << p.text.ingredientLines.join(QStringLiteral("\n  ")) << "\n--- Zubereitung:\n"
            << p.text.directionLines.join(QStringLiteral("\n")) << "\n--- nicht zugeordnet:\n  " << p.unassigned.join(QStringLiteral("\n  ")) << "\n";
        const Recipe r = RecipeScan::toRecipe(p);
        out << "--- Rezept: " << r.title << " / " << r.servingsText() << " / " << qRound(r.nutrition.perServing.kcal) << " kcal je Portion / Tags: "
            << r.tags.join(QStringLiteral(", ")) << "\n";
        return 0;
    }
    // coretest --unmatched <dateien…>: Zutaten ohne Nährwert-Zuordnung zählen (TSV: Anzahl, Name, Beispiele)
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--unmatched")) {
        QHash<QString, int> count;
        QHash<QString, QStringList> examples;
        int recipes = 0, lines = 0, unmatched = 0;
        for (int a = 2; a < argc; ++a) {
            for (const Recipe &r : Importers::importFile(QString::fromLocal8Bit(argv[a]), Importers::Format::Unknown).recipes) {
                if (Nutrition::isMenu(r)) continue;   // Menüfolgen: „Zutaten“ sind Gerichte
                ++recipes;
                for (const Ingredient &i : r.ingredients) {
                    if (i.heading) continue;
                    ++lines;
                    if (!i.food.isEmpty()) continue;
                    ++unmatched;
                    const QString key = FoodTable::normalize(i.name);
                    count[key]++;
                    if (examples[key].size() < 3 && !examples[key].contains(i.displayLine())) examples[key] << i.displayLine();
                }
            }
        }
        QStringList keys = count.keys();
        std::sort(keys.begin(), keys.end(), [&](const QString &x, const QString &y) { return count[x] != count[y] ? count[x] > count[y] : x < y; });
        out << "# " << recipes << " Rezepte, " << lines << " Zutatenzeilen, " << unmatched << " ohne Zuordnung, " << keys.size() << " verschiedene\n";
        for (const QString &k : keys) out << count[k] << "\t" << k << "\t" << examples[k].join(QStringLiteral(" | ")) << "\n";
        return 0;
    }
    // coretest --dups <rezeptdatei>: Sammlung in eine Testdatenbank laden und Doubletten anzeigen
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--dups")) {
        QTemporaryDir tmp;
        RecipeDb &db = RecipeDb::instance();
        db.create(tmp.filePath(QStringLiteral("d")), QStringLiteral("d"));
        db.beginBatch();
        for (Recipe r : Importers::importFile(QString::fromLocal8Bit(argv[2]), Importers::Format::Unknown).recipes) db.save(r);
        db.endBatch();
        QElapsedTimer t;
        t.start();
        for (auto st : { Duplicates::Strictness::TitleOnly, Duplicates::Strictness::Normal, Duplicates::Strictness::Generous }) {
            const QList<Duplicates::Group> g = Duplicates::find(db.summaries(), {}, st);
            out << "Stufe " << int(st) << ": " << g.size() << " Gruppen bei " << db.count() << " Rezepten (" << t.restart() << " ms)\n";
            if (st == Duplicates::Strictness::TitleOnly) continue;
            for (const Duplicates::Group &x : g) {
                if (x.reasons == Duplicates::SameTitle) continue;
                QStringList titles;
                for (const QString &id : x.ids) titles << db.summary(id)->title;
                out << "  [" << Duplicates::reasonText(x.reasons) << " " << qRound(x.score * 100) << "%] " << titles.join(QStringLiteral(" | ")) << "\n";
            }
        }
        return 0;
    }
    // coretest --dump <datei>: Import zeigen (Titel, Ertrag, Tags, Zutaten, Zubereitung, Hinweise)
    // Messung Website-Export: coretest --bench-web <ordner> <anzahl> <themen>
    if (argc >= 4 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--make-samples")) {
        // Beispielrezepte der mobilen App: JSON (tools/samples) → Rezeptpaket mit Nährwerten und Tags
        QFile in(QString::fromLocal8Bit(argv[2]));
        if (!in.open(QIODevice::ReadOnly)) return 2;
        const QJsonArray arr = QJsonDocument::fromJson(in.readAll()).array();
        const QUuid ns(QStringLiteral("{6b1d3c2e-7a43-4f55-9c1e-5e0a8f2a1b77}"));
        const QDateTime when(QDate(2026, 11, 20), QTime(12, 0));
        QList<Recipe> list;
        int problems = 0;
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            Recipe r;
            r.title = o.value("title").toString();
            r.id = QUuid::createUuidV5(ns, r.title).toString(QUuid::WithoutBraces);
            r.servings = o.value("servings").toDouble();
            r.yieldUnit = o.value("yieldUnit").toString();
            r.prepMinutes = o.value("prepMinutes").toInt();
            for (const QJsonValue &t : o.value("tags").toArray()) r.addTag(t.toString());
            r.ingredients = IngredientParser::parseText(o.value("ingredients").toString());
            r.instructions = o.value("instructions").toString();
            r.source = QStringLiteral("ViviaMeals-Beispielrezepte");
            r.sourceFormat = QStringLiteral("ViviaMeals");
            r.language = QStringLiteral("de");
            r.created = r.modified = when;
            Nutrition::analyze(r);
            if (!Nutrition::isMenu(r)) Season::applyTags(r);
            Basenfasten::applyTag(r);
            for (const QString &t : Nutrition::suggestTags(r))
                if (!r.hasTag(t)) r.addTag(t);
            const NutritionInfo &n = r.nutrition;
            QStringList unmatched = n.unmatched;
            if (qEnvironmentVariable("VM_SAMPLE_DEBUG") == r.title || qEnvironmentVariable("VM_SAMPLE_DEBUG") == QLatin1String("*"))
                for (const Ingredient &i : r.ingredients) {
                    const Food *f = FoodTable::instance().find(i.food);
                    out << QString("      %1 | %2 | %3 g | %4 kcal\n").arg(i.displayLine(), i.food).arg(qRound(i.grams))
                               .arg(f ? qRound(f->per100.kcal * i.grams / 100) : 0);
                }
            out << QString("%1 kcal  %2 %  %3").arg(qRound(n.perServing.kcal), 5).arg(qRound(n.coverage() * 100), 3).arg(r.title)
                << (unmatched.isEmpty() ? QString() : QStringLiteral("   ohne: ") + unmatched.join(QStringLiteral(" | "))) << "\n";
            if (!unmatched.isEmpty() || n.perServing.kcal <= 0) ++problems;
            list << r;
        }
        RecipePackage::Options po;
        po.name = QStringLiteral("ViviaMeals-Beispielrezepte");
        po.description = QStringLiteral("Beispielrezepte der ViviaMeals-App");
        po.author = QStringLiteral("Michael Bergmann");
        po.images = false;
        po.foods = false;
        QString err;
        const bool ok = RecipePackage::write(QString::fromLocal8Bit(argv[3]), list, po, &err);
        out << list.size() << " Rezepte, " << problems << " mit nicht zugeordneten Zutaten" << (ok ? "" : " – Schreibfehler: " + err) << "\n";
        return ok ? 0 : 1;
    }
    if (argc >= 5 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--bench-web")) {
        const QString base = QString::fromLocal8Bit(argv[2]);
        const int n = QString::fromLocal8Bit(argv[3]).toInt(), nt = QString::fromLocal8Bit(argv[4]).toInt();
        QDir(base).removeRecursively();
        RecipeDb &db = RecipeDb::instance();
        QString err;
        if (!db.create(base + "/db", "Bench", &err)) { fprintf(stderr, "%s\n", qPrintable(err)); return 1; }
        QElapsedTimer t;
        t.start();
        db.beginBatch();
        for (int i = 0; i < n; ++i) {
            Recipe r;
            r.title = QStringLiteral("Rezept %1").arg(i);
            r.servings = 4;
            for (const char *l : { "200 g Mehl", "2 Eier", "100 ml Milch", "1 Prise Salz" }) r.ingredients << IngredientParser::parseLine(QString::fromUtf8(l));
            r.instructions = QStringLiteral("Alles verrühren und backen.");
            for (int k = 0; k < 4; ++k) r.tags << QStringLiteral("thema%1").arg((i * 7 + k * 13) % nt);
            Nutrition::analyze(r);
            db.save(r);
        }
        db.endBatch();
        fprintf(stderr, "DB angelegt: %lld ms\n", t.restart());
        WebsiteExport::Options o;
        o.legal.name = "A"; o.legal.street = "B"; o.legal.zipCity = "C"; o.legal.email = "a@b.de";
        o.siteUrl = "https://rezepte.beispiel.de/";
        int calls = 0;
        qint64 maxGap = 0, last = 0;
        QElapsedTimer gap;
        gap.start();
        WebsiteExport::exportSite(base + "/site", o, &err, [&](int, int) {
            ++calls;
            maxGap = qMax(maxGap, gap.elapsed() - last);
            last = gap.elapsed();
            return true;
        });
        maxGap = qMax(maxGap, gap.elapsed() - last);
        fprintf(stderr, "Export: %lld ms, Fortschritt %d-mal, längste Pause ohne Fortschritt %lld ms\n", t.elapsed(), calls, maxGap);
        return 0;
    }
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--dump")) {
        const auto res = Importers::importFile(QString::fromLocal8Bit(argv[2]), Importers::Format::Unknown);
        for (const Recipe &r : res.recipes) {
            out << "=== " << r.title << " (" << r.servingsText() << ", " << r.prepMinutes << " min, Bild " << (r.image.size() * 3 / 4 / 1024)
                << " KB, Sprache " << r.language << ")\n";
            out << "Quelle: " << r.source << "\nTags: " << r.tags.join(", ") << "\nkcal/Portion: " << qRound(r.nutrition.perServing.kcal)
                << "  Abdeckung " << qRound(r.nutrition.coverage() * 100) << " %\n";
            for (const Ingredient &i : r.ingredients) out << (i.heading ? "  == " : "  - ") << i.displayLine() << (i.food.isEmpty() || i.heading ? QString() : "  [" + i.food + "]") << "\n";
            out << r.instructions << "\n\n";
        }
        for (const QString &w : res.warnings) out << "Hinweis: " << w << "\n";
        out.flush();
        return 0;
    }
    // coretest --odt <rezeptdatei> <ordner>: alle Rezepte als .odt (mit Testbild) schreiben
    if (argc >= 4 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--odt")) {
        const auto res = Importers::importFile(QString::fromLocal8Bit(argv[2]), Importers::Format::Unknown);
        QImage img(800, 600, QImage::Format_RGB32);
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) img.setPixel(x, y, qRgb(60 + x / 5, 120 + y / 6, 200 - x / 8));
        QByteArray png;
        QBuffer buf(&png);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");
        int n = 0;
        for (Recipe r : res.recipes) {
            if (n % 2 == 0) r.image = QString::fromLatin1(png.toBase64());
            QString err;
            const QString f = QDir(QString::fromLocal8Bit(argv[3])).filePath(QStringLiteral("rezept-%1.odt").arg(++n));
            if (!OdtExport::write(r, f, {}, &err)) out << "FEHLER " << err << "\n";
            else out << f << "\n";
        }
        return 0;
    }
    // coretest --dump <datei>: Import anzeigen (Titel, Zutaten mit Zuordnung, Anleitung)
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--dump")) {
        const auto res = Importers::importFile(QString::fromLocal8Bit(argv[2]), Importers::Format::Unknown);
        for (const Recipe &r : res.recipes) {
            out << "### " << r.title << "  [" << r.language << "] " << r.servingsText() << " " << r.tags.join(QLatin1Char(','))
                << QStringLiteral("  | %1 kcal, %2 g/Portion %3").arg(qRound(r.nutrition.perServing.kcal)).arg(qRound(MealTypes::servingGrams(r)))
                       .arg(MealTypes::healthNotes(MealTypes::from(r)).join(QLatin1Char(','))) << "\n";
            for (const Ingredient &i : r.ingredients)
                out << "  " << (i.heading ? QStringLiteral("== ") : QString()) << i.displayLine() << "   -> " << (i.food.isEmpty() ? QStringLiteral("??") : i.food) << "\n";
            if (!r.source.isEmpty()) out << "  [Quelle] " << r.source << "\n";
            out << r.instructions << "\n\n";
        }
        for (const QString &w : res.warnings) out << "WARN " << w << "\n";
        return 0;
    }
    out << "Lebensmittel: " << FoodTable::instance().all().size() << "\n";

    IngredientParser::Options de, en;
    en.translate = true;
    out << "Zutatenzeilen:\n";
    line(QStringLiteral("200 g Mehl"), de, 200, QStringLiteral("g"), QStringLiteral("Mehl"));
    line(QStringLiteral("1 1/2 EL Olivenöl"), de, 1.5, QStringLiteral("EL"), QStringLiteral("Olivenöl"));
    line(QStringLiteral("2-3 Zehen Knoblauch, fein gehackt"), de, 2, QStringLiteral("Zehe"), QStringLiteral("Knoblauch"));
    line(QStringLiteral("½ TL Salz"), de, 0.5, QStringLiteral("TL"), QStringLiteral("Salz"));
    line(QStringLiteral("4 Eier"), de, 4, QString(), QStringLiteral("Eier"));
    line(QStringLiteral("2 gr. Zwiebeln"), de, 2, QString(), QStringLiteral("Zwiebeln"));
    line(QStringLiteral("1 c all-purpose flour, sifted"), en, 130, QStringLiteral("g"), QStringLiteral("Weizenmehl"));
    line(QStringLiteral("2 cups milk"), en, 475, QStringLiteral("ml"), QStringLiteral("Milch"));
    line(QStringLiteral("1 lb ground beef"), en, 455, QStringLiteral("g"), QStringLiteral("Rinderhackfleisch"));
    line(QStringLiteral("2 T butter"), en, 2, QStringLiteral("EL"), QStringLiteral("Butter"));
    line(QStringLiteral("1 t salt"), en, 1, QStringLiteral("TL"), QStringLiteral("Salz"));
    line(QStringLiteral("1 (16 oz) can diced tomatoes"), en, 455, QStringLiteral("g"), QString());
    line(QStringLiteral("3 large eggs"), en, 3, QString(), QStringLiteral("Eier"));
    CHECK(IngredientParser::isHeading(QStringLiteral("== Für den Teig ==")), "Überschrift");
    CHECK(IngredientParser::isHeading(QStringLiteral("Für die Soße:")), "Überschrift mit Doppelpunkt");

    out << "Text: " << Units::convertTextMeasures(QStringLiteral("Bake at 350 degrees F in a 9x13 inch pan, cut into 1-inch cubes.")) << "\n";

    // Nährwerte eines einfachen Rezepts
    Recipe r;
    r.title = QStringLiteral("Test");
    r.servings = 2;
    r.ingredients = IngredientParser::parseText(QStringLiteral("100 g Zucker\n100 g Butter\n2 Eier\nSalz"));
    Nutrition::analyze(r);
    out << "Nährwerte Test: " << r.nutrition.total.kcal << " kcal, je Portion " << r.nutrition.perServing.kcal << "\n";
    CHECK(std::fabs(r.nutrition.total.kcal - (400 + 740 + 2 * 58 * 1.37)) < 5, "kcal Testrezept");
    CHECK(r.nutrition.matched == 3 && r.nutrition.countable == 3, "Zählung");

    // Importe
    for (const QString &file : { QStringLiteral(":/samples/beispiele.rk"), QStringLiteral(":/samples/beispiele.mmf") }) {
        QFile f(file);
        f.open(QIODevice::ReadOnly);
        const QString text = TextCodec::decode(f.readAll());
        const Importers::Format fmt = Importers::detect(text);
        const Importers::Result res = fmt == Importers::Format::RezKonv ? Importers::parseRezKonv(text) : Importers::parseMealMaster(text);
        out << "\n=== " << file << " (" << Importers::formatName(fmt) << "): " << res.recipes.size() << " Rezepte\n";
        for (const QString &w : res.warnings) out << "  Warnung: " << w << "\n";
        for (const Recipe &rec : res.recipes) {
            out << "--- " << rec.title << " | " << rec.servingsText() << " | Sprache " << rec.language << " | Tags " << rec.tags.join(", ")
                << "\n";
            for (const Ingredient &i : rec.ingredients)
                out << "    " << (i.heading ? "## " : "") << i.displayLine() << "   {" << i.food << " " << Fmt::number(i.grams, 0) << " g}\n";
            out << "    Quelle: " << rec.source << "\n";
            out << "    Nährwerte/Portion: " << Fmt::kcal(rec.nutrition.perServing.kcal) << " kcal, E " << Fmt::number(rec.nutrition.perServing.protein)
                << " F " << Fmt::number(rec.nutrition.perServing.fat) << " KH " << Fmt::number(rec.nutrition.perServing.carbs)
                << " | zugeordnet " << rec.nutrition.matched << "/" << rec.nutrition.countable << " ohne: " << rec.nutrition.unmatched.join(", ") << "\n";
            out << "    Anleitung: " << rec.instructions.left(160).replace('\n', " / ") << " …\n";
        }
        CHECK(res.recipes.size() >= 3, "Anzahl Rezepte " + file);
        // LaTeX-Export (Prüfung der Übersetzbarkeit: siehe tests/README bzw. pdflatex)
        if (argc > 1)
            for (int k = 0; k < res.recipes.size(); ++k)
                for (int cls = 0; cls < 2; ++cls) {
                    LatexExport::Options lo;
                    lo.docClass = cls ? LatexExport::DocClass::Book : LatexExport::DocClass::ScrBook;
                    lo.mode = LatexExport::Mode::Standalone;   // eigenständig übersetzbar
                    const QString f = QStringLiteral("%1/%2_%3_%4.tex").arg(QString::fromLocal8Bit(argv[1])).arg(QFileInfo(file).completeBaseName()).arg(k).arg(cls ? "book" : "scrbook");
                    CHECK(LatexExport::exportRecipe(res.recipes[k], f, lo), "LaTeX " + f);
                }
    }

    // ---- CSV-Import eigener Nährwerte
    {
        QTemporaryDir ct;
        auto writeBytes = [&](const QString &name, const QByteArray &b) {
            QFile f(ct.filePath(name));
            f.open(QIODevice::WriteOnly);
            f.write(b);
            return ct.filePath(name);
        };
        // 1. deutsche Excel-Tabelle: Semikolon, Dezimalkomma, Windows-1252, Feld in Anführungszeichen
        QByteArray de = "Bezeichnung;Kategorie;Brennwert (kJ);Energie (kcal);Fett (g);davon ges\xe4ttigte Fetts\xe4uren (g);"
                        "Kohlenhydrate (g);davon Zucker (g);Ballaststoffe (g);Eiwei\xdf (g);Salz (g)\r\n"
                        "Dinkelvollkornmehl;Getreide;1402;335;2,5;0,4;61;1;10;14;0,01\r\n"
                        "\"Gr\xfcnkern; geschrotet\";;1440;344;2,7;0,5;63;1,5;8,8;11;<0,1\r\n"
                        "Hafer-Joghurt natur;Milch;259;;2,8;0,3;7,6;2,4;1,2;1,2;0,1\r\n"
                        ";;;;;;;;;;\r\n";
        FoodCsv::Table t;
        QString err;
        CHECK(FoodCsv::readTable(writeBytes(QStringLiteral("de.csv"), de), &t, &err), "CSV lesen: " + err);
        CHECK(t.delimiter == QLatin1Char(';') && t.encoding == QLatin1String("Windows-1252"), "Trennzeichen/Zeichensatz " + t.encoding);
        const FoodCsv::Mapping m = FoodCsv::autoMap(t.header);
        QStringList map;
        for (int f = 0; f < FoodCsv::FieldCount; ++f)
            map << QStringLiteral("%1=%2").arg(FoodCsv::fieldName(FoodCsv::Field(f))).arg(m.col[f] >= 0 ? t.header[m.col[f]] : QStringLiteral("-"));
        out << "CSV-Zuordnung: " << map.join(" | ") << "\n";
        CHECK(m.col[FoodCsv::Name] == 0 && m.col[FoodCsv::KJ] == 2 && m.col[FoodCsv::Kcal] == 3 && m.col[FoodCsv::SatFat] == 5
                  && m.col[FoodCsv::Fat] == 4 && m.col[FoodCsv::Sugar] == 7 && m.col[FoodCsv::Carbs] == 6 && m.col[FoodCsv::Protein] == 9
                  && m.col[FoodCsv::Salt] == 10 && m.col[FoodCsv::Category] == 1,
              "automatische Zuordnung (deutsch)");
        FoodCsv::Options o;
        o.source = QStringLiteral("Test-CSV");
        QStringList warn;
        const QList<Food> foods = FoodCsv::convert(t, m, o, &warn);
        for (const Food &f : foods)
            out << "  " << f.name << " [" << f.category << "] " << f.per100.kcal << " kcal, Fett " << f.per100.fat << ", Salz " << f.per100.salt << "\n";
        CHECK(foods.size() == 3, "3 Lebensmittel");
        CHECK(foods.size() == 3 && foods[1].name == QStringLiteral("Grünkern; geschrotet") && std::fabs(foods[1].per100.salt - 0.05) < 1e-9,
              "Anführungszeichen, Umlaute, <-Wert");
        CHECK(foods.size() == 3 && std::fabs(foods[2].per100.kcal - 259 / 4.184) < 0.1 && foods[2].category == QLatin1String("milch"), "kJ→kcal, Kategorie");
        CHECK(foods.size() == 3 && foods[1].category == QLatin1String("getreide"), "ohne Kategorie: vom ähnlichen eingebauten Eintrag (Grünkern)");
        // 2. Open-Food-Facts-Export: Tabulator, energy_100g in kJ, Natrium in g
        QByteArray off = "code\tproduct_name\tgeneric_name\tcategories\tenergy_100g\tenergy-kcal_100g\tfat_100g\tsaturated-fat_100g\t"
                         "carbohydrates_100g\tsugars_100g\tfiber_100g\tproteins_100g\tsodium_100g\n"
                         "400\tKichererbsen-Aufstrich\tHummus\ten:spreads\t1100\t\t18\t2\t12\t1\t5\t7\t0.4\n";
        FoodCsv::Table t2;
        CHECK(FoodCsv::readTable(writeBytes(QStringLiteral("off.csv"), off), &t2, &err), "OFF lesen");
        const FoodCsv::Mapping m2 = FoodCsv::autoMap(t2.header);
        CHECK(m2.col[FoodCsv::Name] == 1 && m2.col[FoodCsv::KJ] == 4 && m2.col[FoodCsv::Kcal] == 5 && m2.col[FoodCsv::Sodium] == 12
                  && m2.col[FoodCsv::Fat] == 6 && m2.col[FoodCsv::SatFat] == 7,
              "automatische Zuordnung (Open Food Facts)");
        const QList<Food> f2 = FoodCsv::convert(t2, m2, o);
        CHECK(f2.size() == 1 && std::fabs(f2[0].per100.kcal - 1100 / 4.184) < 0.1 && std::fabs(f2[0].per100.salt - 1.0) < 1e-6,
              "OFF: leere kcal → kJ, Natrium → Salz");
        // 3. USDA FoodData Central (Aufbau wie Foundation Foods/SR Legacy)
        QDir(ct.path()).mkpath(QStringLiteral("fdc"));
        writeBytes(QStringLiteral("fdc/food.csv"), "\"fdc_id\",\"data_type\",\"description\",\"food_category_id\",\"publication_date\"\n"
                                                    "\"1001\",\"sr_legacy_food\",\"Butter, salted\",\"1\",\"2019-04-01\"\n"
                                                    "\"1002\",\"foundation_food\",\"Lentils, dry\",\"16\",\"2020-10-30\"\n"
                                                    "\"1003\",\"sub_sample_food\",\"Lentils, dry (Probe)\",\"16\",\"2020-10-30\"\n");
        writeBytes(QStringLiteral("fdc/food_category.csv"), "\"id\",\"code\",\"description\"\n\"1\",\"0100\",\"Dairy and Egg Products\"\n"
                                                             "\"16\",\"1600\",\"Legumes and Legume Products\"\n");
        writeBytes(QStringLiteral("fdc/nutrient.csv"), "\"id\",\"name\",\"unit_name\",\"nutrient_nbr\",\"rank\"\n"
                                                        "\"1003\",\"Protein\",\"G\",\"203\",\"600\"\n\"1004\",\"Total lipid (fat)\",\"G\",\"204\",\"800\"\n"
                                                        "\"1005\",\"Carbohydrate, by difference\",\"G\",\"205\",\"1110\"\n\"1008\",\"Energy\",\"KCAL\",\"208\",\"300\"\n"
                                                        "\"2047\",\"Energy (Atwater General Factors)\",\"KCAL\",\"957\",\"280\"\n"
                                                        "\"1093\",\"Sodium, Na\",\"MG\",\"307\",\"5800\"\n\"1258\",\"Fatty acids, total saturated\",\"G\",\"606\",\"9700\"\n");
        writeBytes(QStringLiteral("fdc/food_nutrient.csv"), "\"id\",\"fdc_id\",\"nutrient_id\",\"amount\",\"data_points\"\n"
                                                             "\"1\",\"1001\",\"1008\",\"717\",\"\"\n\"2\",\"1001\",\"1004\",\"81.11\",\"\"\n"
                                                             "\"3\",\"1001\",\"1093\",\"643\",\"\"\n\"4\",\"1001\",\"1258\",\"51.37\",\"\"\n"
                                                             "\"5\",\"1002\",\"2047\",\"360\",\"\"\n\"6\",\"1002\",\"1003\",\"23.6\",\"\"\n"
                                                             "\"7\",\"1003\",\"2047\",\"999\",\"\"\n");
        QList<Food> usda;
        CHECK(FoodCsv::isUsdaFolder(ct.filePath(QStringLiteral("fdc"))), "USDA-Ordner erkannt");
        CHECK(FoodCsv::readUsda(ct.filePath(QStringLiteral("fdc")), FoodCsv::Options(), &usda, &err), "USDA lesen: " + err);
        for (const Food &f : usda)
            out << "  USDA " << f.key << " " << f.name << " [" << f.category << "] " << f.per100.kcal << " kcal, Salz " << f.per100.salt << "\n";
        CHECK(usda.size() == 2, "USDA: Einzelprobe ausgelassen");
        CHECK(usda.size() == 2 && usda[0].name == QLatin1String("Butter, salted") && std::fabs(usda[0].per100.salt - 1.6075) < 1e-3
                  && usda[0].category == QLatin1String("milch") && std::fabs(usda[0].per100.satFat - 51.37) < 1e-6,
              "USDA: Butter (Natrium mg → Salz, Kategorie)");
        CHECK(usda.size() == 2 && std::fabs(usda[1].per100.kcal - 360) < 1e-6 && usda[1].category == QLatin1String("huelsen"), "USDA: Atwater-Energie");
        // 4. Übernehmen, eingebaute Werte überschreiben, wieder entfernen, Export/Vorlage einlesen
        FoodCsv::Options ov;
        ov.source = QStringLiteral("Test-Überschreiben");
        ov.overrideBuiltin = true;
        Food ownButter;
        FoodCsv::Table tb;
        writeBytes(QStringLiteral("butter.csv"), "Name;kcal;Fett\nButter;700;77\n");
        FoodCsv::readTable(ct.filePath(QStringLiteral("butter.csv")), &tb);
        const QList<Food> ob = FoodCsv::convert(tb, FoodCsv::autoMap(tb.header), ov);
        CHECK(ob.size() == 1 && ob[0].key == QLatin1String("butter") && ob[0].aliases.contains(QStringLiteral("unsalted butter")), "eingebaute Butter überschreiben");
        FoodTable &ft = FoodTable::instance();
        CHECK(ft.saveUserFoods(ob, true) == 1 && std::fabs(ft.match(QStringLiteral("Butter"))->per100.kcal - 700) < 1e-6, "eigener Wert wirkt");
        CHECK(ft.removeUserFoodsFrom(QStringLiteral("Test-Überschreiben")) == 1 && std::fabs(ft.match(QStringLiteral("Butter"))->per100.kcal - 740) < 1e-6,
              "Herkunft entfernen → eingebauter Wert");
        CHECK(ft.saveUserFoods(foods, true) == 3 && ft.match(QStringLiteral("Dinkelvollkornmehl"))->key == QLatin1String("csv_dinkelvollkornmehl"),
              "importierte Zutat wird zugeordnet");
        const QString exp = ct.filePath(QStringLiteral("export.csv"));
        CHECK(FoodCsv::exportUserFoods(exp, &err), "Export");
        FoodCsv::Table te;
        CHECK(FoodCsv::readTable(exp, &te) && te.rows.size() == 3, "Export wieder einlesen");
        const QList<Food> back = FoodCsv::convert(te, FoodCsv::autoMap(te.header), o);
        CHECK(back.size() == 3 && std::fabs(back[0].per100.kcal - foods[0].per100.kcal) < 1 && back[0].category == foods[0].category,
              "Export/Import verlustfrei");
        CHECK(FoodCsv::writeTemplate(ct.filePath(QStringLiteral("vorlage.csv"))), "Vorlage");
        FoodCsv::Table tv;
        FoodCsv::readTable(ct.filePath(QStringLiteral("vorlage.csv")), &tv);
        CHECK(FoodCsv::convert(tv, FoodCsv::autoMap(tv.header), o).size() == 2, "Vorlage einlesbar");
        ft.removeUserFoodsFrom(QStringLiteral("Test-CSV"));
        CHECK(FoodCsv::number(QStringLiteral("1.234,5")) == 1234.5 && FoodCsv::number(QStringLiteral("1,234.5")) == 1234.5, "Zahlenformate");
    }

    // Datenbank
    QTemporaryDir tmp;
    RecipeDb &db = RecipeDb::instance();
    CHECK(db.create(tmp.filePath(QStringLiteral("db")), QStringLiteral("Test")), "Datenbank anlegen");
    Recipe a = r;
    CHECK(db.save(a), "speichern");
    Recipe b;
    CHECK(db.load(a.id, &b) && b.title == a.title && b.ingredients.size() == a.ingredients.size(), "laden");
    CHECK(std::fabs(b.nutrition.perServing.kcal - a.nutrition.perServing.kcal) < 1, "Nährwerte gespeichert");
    Recipe probe;
    probe.title = QStringLiteral("  test ");
    CHECK(db.duplicatesOf(probe).size() == 1, "Doublette");
    db.close();
    CHECK(db.open(tmp.filePath(QStringLiteral("db"))) && db.count() == 1, "wieder öffnen");


    // ---------------------------------------------------------------- Umlaute
    out << "\nUmlaute:\n";
    {
        struct U { const char *in, *want; };
        const U cases[] = {
            { "Gemuesebruehe", "Gemüsebrühe" }, { "Kaese", "Käse" }, { "Weisswein", "Weißwein" }, { "heiss", "heiß" },
            { "Suessspeise", "Süßspeise" }, { "Schuessel", "Schüssel" }, { "Sauerbraten", "Sauerbraten" }, { "Feuer", "Feuer" },
            { "neue", "neue" }, { "Quelle", "Quelle" }, { "zuerst", "zuerst" }, { "eventuell", "eventuell" },
            { "Baguette", "Baguette" }, { "Masse", "Masse" }, { "Wasser", "Wasser" }, { "giessen", "gießen" },
            { "gleichmaessig", "gleichmäßig" }, { "Griess", "Grieß" }, { "Reissalat", "Reissalat" }, { "UEBERBACKEN", "ÜBERBACKEN" },
            { "Balsamicoessig", "Balsamicoessig" }, { "eingeoelt", "eingeölt" }, { "Chilioel", "Chiliöl" }, { "Kakaoeis", "Kakaoeis" },
            { "Menue", "Menü" }, { "Fondue", "Fondue" }, { "Oetker", "Oetker" }, { "Paella", "Paella" }, { "aussen", "außen" },
            { "fuellen", "füllen" }, { "Kloesse", "Klöße" }, { "Muskatnuss", "Muskatnuss" }, { "Essig", "Essig" },
        };
        for (const U &c : cases) {
            const QString got = Umlauts::fixWord(QString::fromUtf8(c.in));
            CHECK(got == QString::fromUtf8(c.want), QStringLiteral("%1 → %2 (erhalten: %3)").arg(QString::fromUtf8(c.in), QString::fromUtf8(c.want), got));
        }
        CHECK(Umlauts::headingCase(QStringLiteral("FÜR DEN TEIG")) == QStringLiteral("Für den Teig"), "Überschrift Groß → normal");
        CHECK(!Umlauts::looksTranscribed(QStringLiteral("Käse und Gemuese")), "Text mit Umlauten bleibt");
        CHECK(Umlauts::looksTranscribed(QStringLiteral("Den Kaese reiben")), "Umschrift erkannt");
        CHECK(Glossary::detectLanguage(QStringLiteral("Den Lauch in Ringe schneiden und mit der Butter dünsten, dann die Brühe zugeben.")) == QLatin1String("de"), "Sprache de");
        CHECK(Glossary::detectLanguage(QStringLiteral("Add the flour and stir until smooth, then bake for 20 minutes.")) == QLatin1String("en"), "Sprache en");
        CHECK(Glossary::detectLanguage(QStringLiteral("Faire cuire les pommes de terre dans l'eau avec du sel pendant 20 minutes, puis ajouter le beurre.")) == QLatin1String("fr"), "Sprache fr");
        CHECK(Glossary::detectLanguage(QStringLiteral("Cuocere la pasta in acqua con sale per 10 minuti, poi aggiungere il sugo e il pepe.")) == QLatin1String("it"), "Sprache it");
    }

    // ---------------------------------------------------------------- winREZKONV (ASCII-Umschrift)
    out << "\nwinREZKONV:\n";
    {
        const QString rk = QStringLiteral(
            "========== REZKONV-Rezept - winREZKONV v1.6.100\n\n"
            "     Titel: Gruenkernbratlinge mit Kaesesosse und gedünstetem Lauchgemue ...\n"
            "Kategorien: Getreide, Kaese\n"
            "     Menge: 4 Personen\n\n"
            "====================BRATLINGE====================\n"
            "    250     Gramm  Gruenkern, geschrotet\n"
            "    0,5     Liter  Gemuesebruehe\n"
            "      1      Prise/n Muskat\n"
            "      2      Essl. Greyerzer; fein\n"
            "                   -gerieben\n"
            "      1            Zitrone: Saft\n"
            "      4      Kugel(n) Vanilleeis\n"
            "      4            Zanderfilets a 125 g\n\n"
            "Den Gruenkern in der heissen Bruehe quellen lassen, in eine Schuessel geben. Bei 180GradC\n"
            "backen und mit Weisswein abloeschen.\n\n"
            ": O-Titel   : Gruenkernbratlinge mit Kaesesosse und gedünstetem\n"
            ": >           Lauchgemuese\n\n"
            "=====\n");
        const auto res = Importers::parseRezKonv(rk);
        CHECK(res.recipes.size() == 1, "ein Rezept");
        if (!res.recipes.isEmpty()) {
            const Recipe &r = res.recipes.first();
            out << "  " << r.title << "\n";
            for (const Ingredient &i : r.ingredients) out << "    " << i.displayLine() << " -> " << i.food << " (" << i.grams << " g)\n";
            out << "  " << r.instructions << "\n";
            // „gedünstetem“ enthält ein echtes ü → Datei nicht reine Umschrift? Titel kommt aus O-Titel
            CHECK(r.title.startsWith(QStringLiteral("Grünkernbratlinge mit Käsesoße")), "voller Titel aus O-Titel");
            CHECK(r.ingredients.size() == 8 && r.ingredients[1].heading == false, "Zutaten ohne Fortsetzungszeilen");
            auto ing = [&](int k) { return k < r.ingredients.size() ? r.ingredients[k] : Ingredient(); };
            CHECK(ing(1).name == QStringLiteral("Grünkern") && ing(1).food == QLatin1String("gruenkern"), "Grünkern erkannt");
            CHECK(ing(2).food == QLatin1String("bruehe"), "Gemüsebrühe erkannt");
            CHECK(ing(3).unit == QLatin1String("Prise"), "Prise/n");
            CHECK(ing(4).food == QLatin1String("hartkaese") && ing(4).note == QStringLiteral("fein gerieben"), "Greyerzer + Fortsetzung");
            CHECK(ing(5).name == QStringLiteral("Zitrone") && ing(5).food == QLatin1String("zitronensaft"), "Zitrone: Saft");
            CHECK(ing(6).unit == QLatin1String("Kugel") && ing(6).food == QLatin1String("speiseeis") && std::fabs(ing(6).grams - 200) < 1, "Kugel(n) Vanilleeis");
            CHECK(ing(7).food == QLatin1String("zander") && std::fabs(ing(7).grams - 500) < 1, "Zanderfilets à 125 g");
            CHECK(r.instructions.contains(QStringLiteral("180° C")) && r.instructions.contains(QStringLiteral("heißen Brühe"))
                      && r.instructions.contains(QStringLiteral("Schüssel")) && r.instructions.contains(QStringLiteral("ablöschen"))
                      && !r.instructions.contains(QStringLiteral("O-Titel")),
                  "Anleitung korrigiert");
        }
        CHECK(FoodTable::instance().match(QStringLiteral("Gruyère"))->key == QLatin1String("hartkaese"), "Gruyère");
        CHECK(FoodTable::instance().match(QStringLiteral("Gemuesebruehe"))->key == QLatin1String("bruehe"), "Gemuesebruehe ohne Umlaute");
        CHECK(FoodTable::instance().match(QStringLiteral("Nelkenpulver"))->key == QLatin1String("gewuerze"), "Nelkenpulver (Wortteil)");
    }

    // ---------------------------------------------------------------- DeepL (Testserver)
    out << "\nDeepL (Testserver):\n";
    {
        QTcpServer server;
        server.listen(QHostAddress::LocalHost);
        QByteArray lastAuth;
        QObject::connect(&server, &QTcpServer::newConnection, [&] {
            QTcpSocket *sock = server.nextPendingConnection();
            auto buf = std::make_shared<QByteArray>();
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, &lastAuth] {
                *buf += sock->readAll();
                const int he = int(buf->indexOf("\r\n\r\n"));
                if (he < 0) return;
                const QByteArray head = buf->left(he);
                int len = 0;
                for (const QByteArray &l : head.split('\n')) {
                    if (l.toLower().startsWith("content-length:")) len = l.mid(15).trimmed().toInt();
                    if (l.toLower().startsWith("authorization:")) lastAuth = l.mid(14).trimmed();
                }
                if (buf->size() < he + 4 + len) return;
                const QByteArray body = buf->mid(he + 4, len);
                QByteArray answer;
                int status = 200;
                if (lastAuth != "DeepL-Auth-Key test:fx") {
                    status = 403;
                } else if (head.startsWith("GET /v2/usage")) {
                    answer = R"({"character_count":1234,"character_limit":500000})";
                } else {
                    const QJsonArray in = QJsonDocument::fromJson(body).object().value(QStringLiteral("text")).toArray();
                    QJsonArray tr;
                    for (const auto &v : in) {
                        static const QHash<QString, QString> dict{ { QStringLiteral("flour"), QStringLiteral("Mehl") },
                                                                   { QStringLiteral("butter"), QStringLiteral("Butter") },
                                                                   { QStringLiteral("melted"), QStringLiteral("geschmolzen") } };
                        const QString t = v.toString();
                        tr.append(QJsonObject{ { QStringLiteral("detected_source_language"), QStringLiteral("EN") },
                                               { QStringLiteral("text"), dict.value(t, QStringLiteral("DE:") + t) } });
                    }
                    answer = QJsonDocument(QJsonObject{ { QStringLiteral("translations"), tr } }).toJson(QJsonDocument::Compact);
                }
                sock->write(QByteArray("HTTP/1.1 ") + QByteArray::number(status) + (status == 200 ? " OK" : " Forbidden")
                            + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                            + QByteArray::number(answer.size()) + "\r\n\r\n" + answer);
                sock->disconnectFromHost();
            });
        });
        qputenv("VIVIAMEALS_DEEPL_URL", QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()).toUtf8());
        DeepL::Usage u;
        QString err;
        CHECK(DeepL::usage(QStringLiteral("test:fx"), &u, &err) && u.characterCount == 1234 && u.characterLimit == 500000, "Kontingent: " + err);
        CHECK(!DeepL::usage(QStringLiteral("falsch"), &u, &err) && err.contains(QStringLiteral("abgelehnt")), "falscher Schlüssel abgelehnt");
        const QString mm = QStringLiteral(
            "MMMMM----- Recipe via Meal-Master (tm) v8.05\n\n"
            "      Title: Simple Cake\n"
            " Categories: Cakes\n"
            "      Yield: 8 servings\n\n"
            "      2 c  flour\n"
            "    1/2 c  butter; melted\n\n"
            "  Mix the flour and the butter until smooth, then bake at 350 F for 30 minutes.\n\n"
            "MMMMM\n");
        Importers::Options opt;
        int calls = 0;
        opt.translator = [&](Recipe &r, QString *e) {
            ++calls;
            return DeepL::translateRecipe(r, QStringLiteral("test:fx"), e);
        };
        auto res = Importers::parseMealMaster(mm, opt);
        CHECK(res.recipes.size() == 1 && calls == 1, "englisches Rezept an DeepL übergeben");
        if (!res.recipes.isEmpty()) {
            const Recipe &r = res.recipes.first();
            out << "  " << r.title << " | " << r.instructions << "\n";
            for (const Ingredient &i : r.ingredients) out << "    " << i.displayLine() << " -> " << i.food << "\n";
            CHECK(r.language == QLatin1String("de") && r.originalLanguage == QLatin1String("en") && r.translatedBy == QLatin1String("DeepL"),
                  "Sprache nach Übersetzung");
            CHECK(r.ingredients.size() == 2 && r.ingredients[0].name == QStringLiteral("Mehl") && r.ingredients[0].unit == QLatin1String("g")
                      && r.ingredients[0].food == QLatin1String("weizenmehl") && r.ingredients[1].note == QStringLiteral("geschmolzen"),
                  "Zutaten übersetzt und zugeordnet");
            CHECK(r.instructions.contains(QStringLiteral("175° C")) || r.instructions.contains(QStringLiteral("180° C")), "°F vor der Übersetzung umgerechnet");
            CHECK(RecipeHtml::languageNote(r).contains(QStringLiteral("Englischen")), "Hinweis „aus dem Englischen übersetzt“");
        }
        // deutsches Rezept geht nie an DeepL
        calls = 0;
        res = Importers::parseRezKonv(QStringLiteral("========== REZKONV-Rezept - winREZKONV v1.6.100\n\n     Titel: Test\n     Menge: 2 Personen\n\n"
                                                     "    200     Gramm  Mehl\n\nDas Mehl mit der Butter und dem Zucker verrühren und backen.\n\n=====\n"),
                                      opt);
        CHECK(res.recipes.size() == 1 && calls == 0 && res.recipes.first().translatedBy.isEmpty(), "deutsches Rezept nicht übersetzt");
        // Fehler → Glossar
        opt.translator = [&](Recipe &r, QString *e) { return DeepL::translateRecipe(r, QStringLiteral("falsch"), e); };
        res = Importers::parseMealMaster(mm, opt);
        if (!res.recipes.isEmpty()) out << "  Glossar: " << res.recipes.first().ingredients.value(0).displayLine() << " | " << res.warnings.join(QStringLiteral("; ")) << "\n";
        CHECK(res.recipes.size() == 1 && res.recipes.first().ingredients.value(0).food == QLatin1String("weizenmehl")
                  && !res.recipes.first().ingredients.value(0).name.startsWith(QLatin1String("DE:")) && res.warnings.size() == 1,
              "bei Fehler Glossar + Warnung");
        qunsetenv("VIVIAMEALS_DEEPL_URL");
    }


    // ---------------------------------------------------------------- Mahlzeit-Arten und Wochenplan
    out << "\nWochenplan:\n";
    {
        QTemporaryDir tmp2;
        RecipeDb &db = RecipeDb::instance();
        CHECK(db.create(tmp2.filePath(QStringLiteral("plan")), QStringLiteral("Plan")), "Plan-Datenbank");
        auto importAll = [&](const QString &f) {
            for (Recipe r : Importers::importFile(f, Importers::Format::Unknown).recipes) db.save(r);
        };
        importAll(QStringLiteral(":/samples/beispiele.rk"));
        importAll(QStringLiteral(":/samples/beispiele.mmf"));
        importAll(QStringLiteral(":/samples/umlaute.rk"));
        MealPlanner::Options o;
        o.goal = Profile::Goal::Lose;
        o.snack = true;
        o.targetKcal = 1700;
        QList<int> n = MealPlanner::slotCounts(o);
        out << "  Kandidaten ohne gesunde Vorschläge (Frühstück/warm/leicht/Zwischenmahlzeit): " << n[0] << "/" << n[1] << "/" << n[2] << "/" << n[3] << "\n";
        for (const QString &x : MealPlanner::notes(o)) out << "  Hinweis: " << x << "\n";
        // Fortschritt: steigend bis zum Ende; Abbruch liefert einen leeren Plan
        int lastDone = -1, calls = 0, lastTotal = 0;
        bool monotone = true;
        MealPlan plan = MealPlanner::create(o, [&](int done, int total, const QString &) {
            if (done < lastDone) monotone = false;
            lastDone = done;
            lastTotal = total;
            ++calls;
            return true;
        });
        CHECK(calls >= 8 && monotone && lastDone == lastTotal && !plan.isEmpty(), "Wochenplan-Fortschritt " + QString::number(calls));
        CHECK(MealPlanner::create(o, [](int done, int, const QString &) { return done < 300; }).isEmpty(), "Wochenplan abgebrochen");
        bool breakfastOk = true, noDessert = true;
        for (const auto &day : plan.days) {
            const RecipeSummary *b = db.summary(day.value(0).recipeId);
            if (b && !b->tags.contains(QStringLiteral("frühstück"))) breakfastOk = false;
            for (const PlanEntry &e : day)
                if (const RecipeSummary *s = db.summary(e.recipeId))
                    if (s->tags.contains(QStringLiteral("desserts")) || s->tags.contains(QStringLiteral("süßspeise"))) noDessert = false;
        }
        CHECK(breakfastOk, "Frühstück nur aus Frühstücksrezepten");
        CHECK(noDessert, "beim Abnehmen keine Desserts/Süßspeisen");
        importAll(QStringLiteral(":/samples/gesund.rk"));
        n = MealPlanner::slotCounts(o);
        out << "  mit gesunden Vorschlägen: " << n[0] << "/" << n[1] << "/" << n[2] << "/" << n[3] << "\n";
        CHECK(n[0] >= 5 && n[3] >= 5 && n[2] >= 10, "Frühstück, Zwischenmahlzeiten und leichte Mahlzeiten verfügbar");
        plan = MealPlanner::create(o);
        int empty = 0;
        bool grams = true;
        for (const auto &day : plan.days)
            for (const PlanEntry &e : day) {
                if (e.recipeId.isEmpty()) ++empty;
                else if (e.grams <= 0) grams = false;
            }
        CHECK(empty == 0, "Plan vollständig");
        CHECK(grams, "Gramm je Mahlzeit bekannt");
        for (int m = 0; m < plan.meals.size(); ++m)
            out << "  " << plan.meals[m] << ": " << plan.days[0][m].title << " – " << MealPlanner::portionText(plan.days[0][m]) << ", "
                << qRound(plan.days[0][m].kcal) << " kcal\n";
        out << "  " << MealPlanner::summary(plan) << "\n";
        // Tagesaufbau beim Abnehmen: Frühstück, Mittag (warm), Zwischenmahlzeit, Abend (leicht)
        CHECK(plan.roles.size() == 4 && plan.roles[1] == MealPlanner::Role::Warm && plan.roles[3] == MealPlanner::Role::Light
                  && plan.meals[3] == QStringLiteral("Abendessen"),
              "Abnehmen: mittags warm, abends leicht");
        auto checkDays = [&](const MealPlan &pl, const QString &what) {
            bool lightOk = true, oneWarm = true, noDouble = true;
            for (const auto &day : pl.days) {
                int warm = 0, meatMeals = 0, fishMeals = 0;
                QStringList starches;
                for (int m = 0; m < day.size(); ++m) {
                    const RecipeSummary *s = db.summary(day[m].recipeId);
                    if (!s) continue;
                    const MealPlanner::Role r = pl.roles[m];
                    if (r == MealPlanner::Role::Warm) ++warm;
                    if (r == MealPlanner::Role::Light && !(MealTypes::classify(MealTypes::from(*s)) & MealTypes::Light)) lightOk = false;
                    if (r == MealPlanner::Role::Warm || r == MealPlanner::Role::Light) {
                        bool meat = false, fish = false;
                        for (const QString &k : s->foods)
                            if (const Food *f = FoodTable::instance().find(k)) {
                                meat |= f->category == QLatin1String("fleisch");
                                fish |= f->category == QLatin1String("fisch");
                            }
                        meatMeals += meat;
                        fishMeals += fish;
                    }
                }
                if (warm != 1) oneWarm = false;
                if (meatMeals > 1 || fishMeals > 1) noDouble = false;
            }
            CHECK(oneWarm, what + ": genau eine warme Hauptmahlzeit je Tag");
            CHECK(lightOk, what + ": leichte Mahlzeit aus leichten Rezepten");
            CHECK(noDouble, what + ": nicht zweimal Fleisch bzw. Fisch am Tag");
        };
        checkDays(plan, QStringLiteral("Abnehmen"));
        const MealPlanner::WeekCheck wc = MealPlanner::weekCheck(plan);
        out << "  Woche: Fisch " << wc.fish << "×, Hülsenfrüchte " << wc.legumes << "×, Fleisch " << wc.meat << "×\n";
        CHECK(wc.fish >= wc.fishMin && wc.fish <= wc.fishMax + 1 && wc.legumes >= wc.legumesMin && wc.meat <= wc.meatMax,
              "Wochenrichtwerte Fisch/Hülsenfrüchte/Fleisch");
        // warm abends
        o.warmEvening = true;
        plan = MealPlanner::create(o);
        CHECK(plan.roles[1] == MealPlanner::Role::Light && plan.roles[3] == MealPlanner::Role::Warm, "warm abends: mittags leicht");
        checkDays(plan, QStringLiteral("warm abends"));
        // gespeicherter Plan behält die Rollen
        const MealPlan again = MealPlan::fromJson(plan.toJson());
        CHECK(again.roles == plan.roles && again.goal == plan.goal, "Plan speichern/laden mit Rollen");
        // Zunehmen: fünf bzw. sechs Mahlzeiten
        o.goal = Profile::Goal::Gain;
        o.warmEvening = false;
        o.targetKcal = 2900;
        plan = MealPlanner::create(o);
        CHECK(plan.meals.size() == 6 && plan.meals[5] == QStringLiteral("Spätmahlzeit") && plan.roles[4] == MealPlanner::Role::Warm,
              "Zunehmen: 6 Mahlzeiten, abends darf warm sein");
        double dayAvg = 0;
        for (int d = 0; d < plan.days.size(); ++d) dayAvg += plan.dayKcal(d) / plan.days.size();
        out << "  Zunehmen: " << plan.meals.join(QStringLiteral(", ")) << " – Ø " << qRound(dayAvg) << " kcal\n";
        o.snack = false;
        CHECK(MealPlanner::layout(o).names.size() == 5, "Zunehmen ohne Spätmahlzeit: 5 Mahlzeiten");
        // alter Plan (vor 0.6.1) ohne Rollen
        QJsonObject old = plan.toJson();
        old.remove(QStringLiteral("roles"));
        old[QStringLiteral("meals")] = QJsonArray{ QStringLiteral("Frühstück"), QStringLiteral("Mittagessen"), QStringLiteral("Abendessen") };
        CHECK(MealPlan::fromJson(old).roles.value(2) == MealPlanner::Role::Warm, "alter Plan: Rollen ergänzt");
        Recipe pud;
        pud.title = QStringLiteral("Grießflammeri mit Kirschsoße");
        CHECK(MealTypes::classify(MealTypes::from(pud)) & MealTypes::Dessert, "Flammeri = Dessert");
        Profile pr;
        pr.weighDay = QDate(2026, 11, 9).dayOfWeek();   // Montag
        CHECK(pr.weighReminderDue(QDate(2026, 11, 9)) && pr.weighReminderDue(QDate(2026, 11, 11)), "Wiegetag-Erinnerung fällig");
        pr.markWeighDone(QDate(2026, 11, 10));
        CHECK(!pr.weighReminderDue(QDate(2026, 11, 12)) && pr.weighReminderDue(QDate(2026, 11, 16)), "erledigt bis zum nächsten Wiegetag");
        pr.weights << WeightEntry{ QDate(2026, 11, 16), 80, {} };
        CHECK(!pr.weighReminderDue(QDate(2026, 11, 17)), "Eintrag am Wiegetag erledigt die Erinnerung");
        CHECK(!Coaching::tipsHtml(pr, QStringLiteral("#000"), QStringLiteral("#f00")).isEmpty(), "Tipps");
        db.close();
    }


    // ---------------------------------------------------------------- Nährwert-Tags
    out << "\nNährwert-Tags:\n";
    {
        const auto res = Importers::importFile(QStringLiteral(":/samples/gesund.rk"), Importers::Format::Unknown);
        auto find = [&](const QString &t) -> Recipe {
            for (const Recipe &r : res.recipes)
                if (r.title.startsWith(t)) return r;
            return Recipe();
        };
        const Recipe quark = find(QStringLiteral("Magerquark"));
        CHECK(quark.hasTag(QStringLiteral("eiweißreich")) && quark.hasTag(QStringLiteral("fettarm")) && !quark.hasTag(QStringLiteral("hochkalorisch")),
              "Magerquark mit Beeren: eiweißreich, fettarm");
        const Recipe sticks = find(QStringLiteral("Gemüsesticks"));
        CHECK(sticks.hasTag(QStringLiteral("vitaminreich")) && sticks.hasTag(QStringLiteral("kalorienarm")), "Gemüsesticks: vitaminreich, kalorienarm");
        const Recipe porridge = find(QStringLiteral("Haferflocken"));
        CHECK(porridge.hasTag(QStringLiteral("reduktionsdiät")), "Porridge: reduktionsdiät");
        const auto rk = Importers::importFile(QStringLiteral(":/samples/umlaute.rk"), Importers::Format::Unknown);
        CHECK(!rk.recipes.isEmpty() && rk.recipes.first().hasTag(QStringLiteral("hochkalorisch"))
                  && !rk.recipes.first().hasTag(QStringLiteral("reduktionsdiät")),
              "Käsespätzle: hochkalorisch, keine Reduktionsdiät");
        const auto bk = Importers::importFile(QStringLiteral(":/samples/beispiele.rk"), Importers::Format::Unknown);
        CHECK(!bk.recipes.isEmpty() && !bk.recipes.first().hasTag(QStringLiteral("vitaminreich")), "Apfelkuchen nicht vitaminreich");
        // abgeleitete Tags werden entfernt, wenn sie nicht mehr passen; ohne Nährwerte bleibt alles
        Recipe r = quark;
        r.addTag(QStringLiteral("hochkalorisch"));
        CHECK(MealTypes::applyNutrientTags(r) == 1 && !r.hasTag(QStringLiteral("hochkalorisch")), "unpassendes Tag entfernt");
        Recipe empty;
        empty.title = QStringLiteral("ohne Nährwerte");
        empty.addTag(QStringLiteral("kalorienarm"));
        CHECK(MealTypes::applyNutrientTags(empty) == 0 && empty.hasTag(QStringLiteral("kalorienarm")), "ohne Nährwerte unverändert");
        Profile w;
        w.weighDay = QDate::currentDate().dayOfWeek();
        w.addWeight(QDate::currentDate(), 72.5);
        w.addWeight(QDate::currentDate().addDays(-7), 73.4);
        w.addWeight(QDate::currentDate(), 72.3);
        CHECK(w.weights.size() == 2 && w.weights.last().kg == 72.3 && w.weights.first().kg == 73.4 && !w.weighReminderDue(),
              "Gewicht eintragen: sortiert, gleicher Tag ersetzt, Erinnerung erledigt");
    }


    // ---------------------------------------------------------------- Ernährungstagebuch
    out << "\nErnährungstagebuch:\n";
    {
        const auto res = Importers::importFile(QStringLiteral(":/samples/gesund.rk"), Importers::Format::Unknown);
        CHECK(res.recipes.size() >= 2, "Rezepte für das Tagebuch");
        const Recipe porridge = res.recipes.value(0);
        const QString pid = QStringLiteral("test-%1").arg(QDateTime::currentMSecsSinceEpoch());
        Diary::Book book(pid);
        Diary::Entry e = Diary::Entry::fromRecipe(porridge, false);
        e.when = QDateTime(QDate(2026, 11, 10), QTime(7, 45));
        e.meal = Diary::mealForTime(e.when.time());
        e.setPortions(1.5);
        CHECK(std::fabs(e.eaten().kcal - porridge.nutrition.perServing.kcal * 1.5) < 0.01 && e.grams > 0, "Portionen → kcal und Gramm");
        const double perGram = porridge.nutrition.perServing.kcal / e.servingGrams;
        e.setGrams(200);
        CHECK(std::fabs(e.eaten().kcal - perGram * 200) < 0.5 && e.byGrams, "Gramm → kcal");
        CHECK(e.meal == QStringLiteral("Frühstück"), "Mahlzeit nach Uhrzeit");
        book.add(e);
        // eigenes Rezept
        Recipe own;
        own.title = QStringLiteral("Mein Salat");
        own.servings = 2;
        own.ingredients = IngredientParser::parseText(QStringLiteral("200 g Feldsalat\n2 EL Rapsöl\n100 g Feta"));
        Nutrition::analyze(own);
        Diary::Entry o = Diary::Entry::fromRecipe(own, true);
        o.when = QDateTime(QDate(2026, 11, 10), QTime(12, 40));
        o.meal = Diary::mealForTime(o.when.time());
        book.add(o);
        Diary::Entry other = o;
        other.id.clear();
        other.when = QDateTime(QDate(2026, 11, 9), QTime(19, 0));
        book.add(other);
        CHECK(book.save(), "Tagebuch speichern");
        Diary::Book again(pid);
        const QList<Diary::Entry> day = again.day(QDate(2026, 11, 10));
        CHECK(day.size() == 2 && day[0].title == porridge.title && day[1].own && day[1].recipe().ingredients.size() == 3, "Tagebuch laden, eigenes Rezept erhalten");
        const double total = again.dayTotal(QDate(2026, 11, 10)).kcal;
        CHECK(std::fabs(total - (perGram * 200 + own.nutrition.perServing.kcal)) < 1, "Tagessumme");
        out << "  10.11.: " << qRound(total) << " kcal (" << day[0].amountText() << " " << day[0].title << ", " << day[1].amountText() << " "
            << day[1].title << ")\n";
        CHECK(again.daysWithEntries().size() == 2, "Tage mit Einträgen");
        again.remove(day[0].id);
        CHECK(again.day(QDate(2026, 11, 10)).size() == 1, "Eintrag löschen");
        Diary::Book::removeFor(pid);
        CHECK(!QFile::exists(Diary::Book::fileFor(pid)), "Tagebuch einer gelöschten Person entfernt");
    }

    out << "\nRezept scannen:\n";
    {
        // Erkennungsfehler korrigieren
        CHECK(RecipeScan::fixLine(QStringLiteral("l/2 TL Salz")) == QStringLiteral("½ TL Salz"), "l/2 → ½");
        CHECK(RecipeScan::fixLine(QStringLiteral("1OO g Mehl")) == QStringLiteral("100 g Mehl"), "1OO → 100");
        CHECK(RecipeScan::fixLine(QStringLiteral("1l Milch")) == QStringLiteral("1 l Milch"), "1l → 1 l");
        CHECK(RecipeScan::fixLine(QStringLiteral("75g Mehl")) == QStringLiteral("75 g Mehl") && RecipeScan::fixLine(QStringLiteral("6EL Sahne")) == QStringLiteral("6 EL Sahne"),
              "Menge und Einheit trennen");
        CHECK(RecipeScan::fixLine(QStringLiteral("11 Fleischbrühe vom Tafelspitz")) == QStringLiteral("1 l Fleischbrühe vom Tafelspitz")
                  && RecipeScan::fixLine(QStringLiteral("11 Eier")) == QStringLiteral("11 Eier"),
              "„11“ vor Flüssigkeit = 1 l");
        CHECK(RecipeScan::fixLine(QStringLiteral("2 El Öl")) == QStringLiteral("2 EL Öl"), "El → EL");
        CHECK(RecipeScan::fixLine(QStringLiteral("Va Bund Petersilie")) == QStringLiteral("½ Bund Petersilie"), "Va → ½");
        CHECK(RecipeScan::fixLine(QStringLiteral("bei 180 *C backen")) == QStringLiteral("bei 180° C backen"), "°C");
        CHECK(RecipeScan::fixLine(QStringLiteral("| ﬁnden")) == QStringLiteral("finden"), "Ligatur, Rahmen");

        // Aufteilung aus Zeilen (wie Tesseract sie liefert: Block, Absatz, Höhe)
        auto L = [](const QString &t, int block, int par, int h) {
            Ocr::Line l;
            l.text = t;
            l.block = block;
            l.par = par;
            l.box = QRect(0, 0, 400, h);
            l.conf = 90;
            return l;
        };
        QList<Ocr::Line> page{
            L(QStringLiteral("Kartoffel-Lauch-"), 1, 1, 60), L(QStringLiteral("Suppe"), 1, 1, 60),
            L(QStringLiteral("Eine wärmende Suppe für kalte Tage, schnell gemacht und sättigend."), 2, 1, 22),
            L(QStringLiteral("Zubereitungszeit: 35 Min."), 3, 1, 22),
            L(QStringLiteral("Zutaten für 4 Personen"), 4, 1, 26),
            L(QStringLiteral("• 600 g Kartoffeln"), 4, 2, 22), L(QStringLiteral("2 Stangen Lauch"), 4, 2, 22),
            L(QStringLiteral("1 Zwiebel, fein"), 4, 2, 22), L(QStringLiteral("gewürfelt"), 4, 2, 22),
            L(QStringLiteral("2 El Rapsöl 1 l Gemüsebrühe"), 4, 2, 22),
            L(QStringLiteral("Salz"), 4, 2, 22), L(QStringLiteral("Pfeffer"), 4, 2, 22),
            L(QStringLiteral("So wird's gemacht"), 5, 1, 26),
            L(QStringLiteral("1. Kartoffeln schälen und würfeln. Lauch putzen, in Ringe schnei-"), 5, 2, 22),
            L(QStringLiteral("den und waschen."), 5, 2, 22),
            L(QStringLiteral("2. Zwiebel im Öl andünsten, Gemüse zugeben und mit der Brühe"), 5, 3, 22),
            L(QStringLiteral("aufgießen. 20 Minuten köcheln lassen, pürieren und abschmecken."), 5, 3, 22),
            L(QStringLiteral("Pro Portion: 210 kcal"), 6, 1, 20),
        };
        const RecipeScan::Parts p = RecipeScan::split(page);
        CHECK(p.text.title == QStringLiteral("Kartoffel-Lauch-Suppe"), "Titel zweizeilig: " + p.text.title);
        CHECK(p.text.yield == QStringLiteral("4 Portionen"), "Portionen: " + p.text.yield);
        CHECK(p.prepMinutes == 35, "Zubereitungszeit");
        CHECK(p.text.ingredientLines.size() == 7, "Zutaten: " + p.text.ingredientLines.join(QStringLiteral(" | ")));
        CHECK(p.text.ingredientLines.value(2) == QStringLiteral("1 Zwiebel, fein gewürfelt"), "Fortsetzungszeile");
        CHECK(p.text.ingredientLines.value(3) == QStringLiteral("2 EL Rapsöl") && p.text.ingredientLines.value(4) == QStringLiteral("1 l Gemüsebrühe"),
              "zwei Spalten in einer Zeile");
        const QString dirText = p.text.directionLines.join(QLatin1Char('\n'));
        CHECK(dirText.contains(QStringLiteral("schnei-")) && dirText.contains(QStringLiteral("aufgießen")), "Zubereitung");
        CHECK(p.unassigned.size() == 3, "Einleitung und Nährwertzeile nicht zugeordnet: " + p.unassigned.join(QStringLiteral(" | ")));
        const Recipe r = RecipeScan::toRecipe(p);
        CHECK(r.servings == 4 && r.ingredients.size() == 7 && r.instructions.contains(QStringLiteral("schneiden und waschen")),
              "Rezept aus Scan (Silbentrennung zusammengefügt)");
        CHECK(r.nutrition.perServing.kcal > 100 && r.prepMinutes == 35 && r.hasTag(QStringLiteral("vegan")), "Nährwerte und Tags beim Scan");
        out << "  " << r.title << ": " << r.servingsText() << ", " << qRound(r.nutrition.perServing.kcal) << " kcal je Portion, Tags "
            << r.tags.join(QStringLiteral(", ")) << "\n";

        // Mengen in eigener Spalte (getrennte Tesseract-Blöcke), Abschnittsüberschrift links davor, Kopf mit
        // Nährwerten und Kategorien, Fußzeile mit Seitenzahl und wiederholtem Titel
        auto B = [](const QString &t, int block, int x, int y, int w, int h) {
            Ocr::Line l;
            l.text = t;
            l.block = block;
            l.par = 1;
            l.box = QRect(x, y, w, h);
            l.conf = 90;
            return l;
        };
        QList<Ocr::Line> cols{
            B(QStringLiteral("Fleischbrühe mit Kräuterflädle"), 1, 230, 250, 1000, 64),
            B(QStringLiteral("200 kcal / 837 kJ je Portion"), 2, 230, 420, 500, 30),
            B(QStringLiteral("Eiweiß 7,4 g - Fett 11,4 g - Kohlenhydrate 17 g"), 2, 230, 480, 900, 28),
            B(QStringLiteral("Suppen - Einlage - Pfannkuchen - Vegetarisch"), 3, 230, 530, 700, 24),
            B(QStringLiteral("Zutaten"), 4, 230, 650, 160, 40),
            // linke Spalte: Überschrift und Mengen
            B(QStringLiteral("Kräuterflädle"), 5, 230, 740, 200, 30),
            B(QStringLiteral("75 g"), 5, 380, 800, 70, 30), B(QStringLiteral("1"), 5, 430, 852, 20, 30),
            B(QStringLiteral("6 EL"), 5, 370, 904, 80, 30),
            // rechte Spalte: Zutaten
            B(QStringLiteral("Mehl"), 6, 480, 800, 80, 30), B(QStringLiteral("Ei, klein"), 6, 480, 852, 120, 30),
            B(QStringLiteral("Sahne"), 6, 480, 904, 90, 30),
            B(QStringLiteral("Zubereitung"), 7, 230, 1100, 220, 40),
            B(QStringLiteral("Mehl, Ei und Sahne verrühren, ruhen lassen und dünne Pfannkuchen backen."), 8, 230, 1180, 1500, 28),
            B(QStringLiteral("Fleischbrühe mit Krauterfladle"), 9, 230, 3300, 400, 24),
            B(QStringLiteral("Seite 1 von 2"), 10, 2000, 3300, 160, 24),
        };
        const RecipeScan::Parts c = RecipeScan::split(cols);
        CHECK(c.text.ingredientLines == QStringList({ QStringLiteral("== Kräuterflädle =="), QStringLiteral("75 g Mehl"), QStringLiteral("1 Ei, klein"),
                                                      QStringLiteral("6 EL Sahne") }),
              "Mengenspalte und Überschrift: " + c.text.ingredientLines.join(QStringLiteral(" | ")));
        CHECK(c.text.directionLines.size() == 1, "Fußzeile nicht in der Zubereitung: " + c.text.directionLines.join(QStringLiteral(" | ")));
        CHECK(c.text.categories.size() == 4 && c.unassigned.size() == 2, "Kategorien und Nährwerte im Kopf");

        // Ohne Überschriften: Zutatenblock und Anleitung aus der Form erkennen
        QList<Ocr::Line> plain{
            L(QStringLiteral("Quarkspeise"), 1, 1, 40),
            L(QStringLiteral("500 g Magerquark"), 2, 1, 20), L(QStringLiteral("250 g Erdbeeren"), 2, 1, 20), L(QStringLiteral("2 EL Honig"), 2, 1, 20),
            L(QStringLiteral("Die Erdbeeren waschen und halbieren. Quark mit Honig glatt rühren und"), 3, 1, 20),
            L(QStringLiteral("die Früchte unterheben. Kalt servieren."), 3, 1, 20),
        };
        const RecipeScan::Parts q = RecipeScan::split(plain);
        CHECK(q.text.title == QStringLiteral("Quarkspeise") && q.text.ingredientLines.size() == 3 && q.text.directionLines.size() == 2,
              "ohne Überschriften: " + q.text.ingredientLines.join(QStringLiteral(" | ")) + " // " + q.text.directionLines.join(QStringLiteral(" | ")));

        // Seite rendern: Text links, Foto rechts oben
        QImage pageImg(1700, 2200, QImage::Format_RGB32);
        pageImg.fill(Qt::white);
        const QRect photoRect(1000, 150, 560, 420);
        {
            QPainter pt(&pageImg);
            QLinearGradient grad(photoRect.topLeft(), photoRect.bottomRight());
            grad.setColorAt(0, QColor(200, 120, 40));
            grad.setColorAt(1, QColor(60, 140, 60));
            pt.fillRect(photoRect, grad);
            QRandomGenerator rng(7);
            for (int k = 0; k < 4000; ++k)
                pt.fillRect(photoRect.x() + int(rng.bounded(photoRect.width() - 4)), photoRect.y() + int(rng.bounded(photoRect.height() - 4)), 4, 4,
                            QColor::fromHsv(int(rng.bounded(360)), 180, 120 + int(rng.bounded(100))));
            pt.setPen(Qt::black);
            QFont f(QStringLiteral("DejaVu Sans"));
            f.setPixelSize(64);
            f.setBold(true);
            pt.setFont(f);
            pt.drawText(120, 230, QStringLiteral("Linsensalat"));
            f.setPixelSize(36);
            pt.setFont(f);
            pt.drawText(120, 700, QStringLiteral("Zutaten für 2 Personen"));
            f.setBold(false);
            pt.setFont(f);
            const QStringList ingr{ QStringLiteral("150 g Berglinsen"), QStringLiteral("1 rote Paprikaschote"), QStringLiteral("2 Frühlingszwiebeln"),
                                    QStringLiteral("3 EL Olivenöl"), QStringLiteral("2 EL Apfelessig"), QStringLiteral("1 TL Senf") };
            int y = 770;
            for (const QString &t : ingr) {
                pt.drawText(120, y, t);
                y += 56;
            }
            f.setBold(true);
            pt.setFont(f);
            y += 50;
            pt.drawText(120, y, QStringLiteral("Zubereitung"));
            f.setBold(false);
            pt.setFont(f);
            const QStringList dirs{ QStringLiteral("Die Linsen in Wasser etwa 25 Minuten garen und abtropfen"),
                                    QStringLiteral("lassen. Paprika und Frühlingszwiebeln klein schneiden."),
                                    QStringLiteral("Öl, Essig und Senf verrühren und alles mischen.") };
            y += 70;
            for (const QString &t : dirs) {
                pt.drawText(120, y, t);
                y += 56;
            }
        }
        const QImage norm = RecipeScan::normalize(pageImg);
        const QList<QRect> photos = RecipeScan::findPhotos(norm);
        CHECK(photos.size() == 1, "genau ein Foto gefunden: " + QString::number(photos.size()));
        if (!photos.isEmpty()) {
            const QRect inter = photos.first().intersected(photoRect);
            CHECK(inter.width() * inter.height() > 0.85 * photoRect.width() * photoRect.height()
                      && photos.first().width() * photos.first().height() < 1.4 * photoRect.width() * photoRect.height(),
                  "Fotobereich passt");
        }
        const QString exe = Ocr::findTesseract();
        if (exe.isEmpty()) {
            out << "  (Tesseract nicht installiert – Texterkennung übersprungen)\n";
        } else {
            out << "  Tesseract " << Ocr::version(exe) << ", Sprachen " << Ocr::languages(exe).join(QLatin1Char(',')) << "\n";
            QList<Ocr::Line> lines;
            QString err;
            const bool ok = Ocr::recognize(RecipeScan::blank(norm, photos), exe, Ocr::defaultLanguages(Ocr::languages(exe)), &lines, &err);
            CHECK(ok, "Texterkennung: " + err);
            const RecipeScan::Parts s = RecipeScan::split(lines);
            CHECK(s.text.title == QStringLiteral("Linsensalat"), "OCR Titel: " + s.text.title);
            CHECK(s.text.yield == QStringLiteral("2 Portionen"), "OCR Portionen: " + s.text.yield);
            CHECK(s.text.ingredientLines.size() == 6, "OCR Zutaten: " + s.text.ingredientLines.join(QStringLiteral(" | ")));
            CHECK(s.text.directionLines.join(QLatin1Char(' ')).contains(QStringLiteral("Senf verrühren")), "OCR Zubereitung");
            const Recipe sr = RecipeScan::toRecipe(s);
            CHECK(sr.nutrition.coverage() > 0.8, "OCR Nährwerte zugeordnet");
            out << "  OCR: " << sr.title << ", " << qRound(sr.nutrition.perServing.kcal) << " kcal je Portion: " << s.text.ingredientLines.join(QStringLiteral(" | "))
                << "\n";
        }
    }

    out << "\nNährwerttabelle (Erweiterung aus den Rezeptarchiven):\n";
    {
        const QList<QPair<QString, QString>> cases{
            { QStringLiteral("Fett für die Form"), QStringLiteral("margarine") }, { QStringLiteral("Plattenfett"), QStringLiteral("kokosfett") },
            { QStringLiteral("Kokos-Mandel-Konfekt"), QStringLiteral("marzipan") }, { QStringLiteral("Raffaello"), QStringLiteral("marzipan") },
            { QStringLiteral("Rehrückenmedaillons"), QStringLiteral("wild") }, { QStringLiteral("Kalbsfilet"), QStringLiteral("kalbfleisch") },
            { QStringLiteral("Lammkeule"), QStringLiteral("lamm") }, { QStringLiteral("Creme double"), QStringLiteral("creme_double") },
            { QStringLiteral("Amaretto"), QStringLiteral("likoer") }, { QStringLiteral("Rum"), QStringLiteral("spirituosen") },
            { QStringLiteral("Spekulatius"), QStringLiteral("kekse") }, { QStringLiteral("Esskastanien"), QStringLiteral("maronen") },
            { QStringLiteral("Rote Currypaste"), QStringLiteral("wuerzpaste") }, { QStringLiteral("Hoisinsauce"), QStringLiteral("hoisinsauce") },
            { QStringLiteral("Johannisbeergelee"), QStringLiteral("marmelade") }, { QStringLiteral("Johannisbeer-Rispen"), QStringLiteral("beeren") },
            { QStringLiteral("Wildente"), QStringLiteral("ente") }, { QStringLiteral("Poularde"), QStringLiteral("huhn_ganz") },
            { QStringLiteral("Cidre"), QStringLiteral("bier") }, { QStringLiteral("Thymianblättchen"), QStringLiteral("kraeuter") },
            { QStringLiteral("Mandelsplitter"), QStringLiteral("mandeln") }, { QStringLiteral("Kuchenglasur"), QStringLiteral("schokolade_zartbitter") },
        };
        QStringList wrong;
        for (const auto &c : cases) {
            const Food *f = FoodTable::instance().match(c.first);
            if (!f || f->key != c.second) wrong << c.first + QStringLiteral(" → ") + (f ? f->key : QStringLiteral("—"));
        }
        CHECK(wrong.isEmpty(), "Zuordnungen: " + wrong.join(QStringLiteral(", ")));
        out << "  " << FoodTable::instance().all().size() << " Lebensmittel, " << cases.size() - wrong.size() << "/" << cases.size() << " Stichproben richtig\n";
    }

    out << "\nMealMaster aus RezKonv (Kochkiste):\n";
    {
        const QString mm = QStringLiteral(
            "*REZKONV* (iau) v0.9i - *DER* Rezeptkonverter\r\n\r\n"
            "MMMMM----- *REZKONV* (iau) v0.9i nach Meal-Master\r\n\r\n"
            "     Title: Leinsamenbrot #1\r\nCategories: Brot, Leinsamen\r\n     Yield: 1 Brot\r\n\r\n"
            "    125 g  Leinsamen\r\n    500 g  Roggenmehl Type 1370;\r\n           -ersatzweise 997\r\n"
            "  1 1/2 tb ;Salz\r\n    200 g  Kefir\r\n\r\n"
            "MMMMM-----------SAUERTEIG (500 G)----------------\r\n     15 g  Hefe\r\n    200 g  Mehl\r\n\r\n"
            "MMMMM-----------ERFASST *RK* AM 24.11.00 VON-----------\r\n           Petra Holzapfel\r\n\r\n"
            "Den Leinsamen mit kochendem Wasser übergießen.\r\n\r\nMMMMM\r\n");
        CHECK(Importers::detect(mm) == Importers::Format::MealMaster, "RezKonv-Ausgabe im MealMaster-Format erkannt");
        const auto res = Importers::parseMealMaster(mm);
        const Recipe r = res.recipes.value(0);
        bool salt = false, kefir = false, holz = false;
        for (const Ingredient &i : r.ingredients) {
            if (i.name == QStringLiteral("Salz")) salt = true;
            if (i.food == QStringLiteral("joghurt")) kefir = true;
            if (i.name.contains(QStringLiteral("Holzapfel"))) holz = true;
        }
        CHECK(res.recipes.size() == 1 && r.title == QStringLiteral("Leinsamenbrot #1") && salt && kefir && !holz
                  && r.source.contains(QStringLiteral("Petra Holzapfel")),
              "Titel, „;Salz“, Kefir, Erfasser als Quelle: " + r.title + " / " + r.source);
        out << "  " << r.title << " – " << r.ingredients.size() << " Zeilen, Quelle: " << r.source << "\n";
    }

    out << "\nDoubletten:\n";
    {
        QTemporaryDir tmpd;
        RecipeDb &db = RecipeDb::instance();
        CHECK(db.create(tmpd.filePath(QStringLiteral("dup")), QStringLiteral("Dup")), "Doubletten-Datenbank");
        auto make = [&](const QString &title, const QString &ings, bool fav = false, bool image = false) {
            Recipe r;
            r.title = title;
            r.servings = 4;
            r.ingredients = IngredientParser::parseText(ings);
            r.instructions = QStringLiteral("Alles verrühren und backen.");
            r.favorite = fav;
            if (image) r.image = QStringLiteral("iVBORw0KGgo=");
            Nutrition::analyze(r);
            db.save(r);
            return r.id;
        };
        const QString cake = QStringLiteral("250 g Magerquark\n100 g Zucker\n3 Eier\n1 Zitrone\n200 g Mehl\n100 g Butter");
        const QString k1 = make(QStringLiteral("Käsekuchen"), cake);
        const QString k2 = make(QStringLiteral("KAESEKUCHEN!"), cake, true);
        const QString k3 = make(QStringLiteral("Käsekuchen"), cake, false, true);
        const QString a1 = make(QStringLiteral("Apfelkuchen vom Blech"), QStringLiteral("1 kg Äpfel\n300 g Mehl\n150 g Butter\n150 g Zucker\n2 Eier\n1 TL Zimt"));
        const QString a2 = make(QStringLiteral("Omas Apfelkuchen vom Blech"), QStringLiteral("1 kg Äpfel\n300 g Mehl\n150 g Butter\n150 g Zucker\n2 Eier"));
        const QString p1 = make(QStringLiteral("Pfannkuchen"), QStringLiteral("250 g Mehl\n500 ml Milch\n3 Eier\n1 Prise Salz\n2 EL Zucker\n2 EL Butter\n1 Päckchen Vanillezucker"));
        const QString p2 = make(QStringLiteral("Eierkuchen nach Art des Hauses"), QStringLiteral("250 g Mehl\n500 ml Milch\n3 Eier\n1 Prise Salz\n2 EL Zucker\n2 EL Butter\n1 Päckchen Vanillezucker"));
        make(QStringLiteral("Linsensuppe"), QStringLiteral("250 g Linsen\n1 Zwiebel\n2 Möhren\n1 l Gemüsebrühe"));
        make(QStringLiteral("Linsensalat"), QStringLiteral("250 g Linsen\n1 Paprikaschote\n2 EL Essig\n3 EL Öl"));
        CHECK(Duplicates::titleKey(QStringLiteral("Käsekuchen")) == Duplicates::titleKey(QStringLiteral("KAESEKUCHEN!")), "Titel vereinheitlicht");
        QList<Duplicates::Group> g = Duplicates::find(db.summaries());
        auto groupOf = [&](const QString &id) -> const Duplicates::Group * {
            for (const Duplicates::Group &x : g)
                if (x.ids.contains(id)) return &x;
            return nullptr;
        };
        const Duplicates::Group *gk = groupOf(k1);
        CHECK(gk && gk->ids.size() == 3 && gk->ids.contains(k2) && gk->ids.contains(k3) && (gk->reasons & Duplicates::SameTitle),
              "drei Käsekuchen in einer Gruppe");
        CHECK(gk && gk->ids.first() != k1, "vollständigstes Rezept (Favorit/Bild) zuerst");
        const Duplicates::Group *ga = groupOf(a1);
        CHECK(ga && ga->ids.contains(a2) && (ga->reasons & Duplicates::SimilarTitle), "„Omas Apfelkuchen vom Blech“ ähnlich");
        const Duplicates::Group *gp = groupOf(p1);
        CHECK(gp && gp->ids.contains(p2) && (gp->reasons & Duplicates::SameIngredients), "Pfannkuchen/Eierkuchen: gleiche Zutaten");
        CHECK(g.size() == 3, "keine Fehltreffer (Linsensuppe/Linsensalat): " + QString::number(g.size()));
        CHECK(Duplicates::find(db.summaries(), {}, Duplicates::Strictness::TitleOnly).size() == 1, "streng: nur gleiche Titel");
        // als „keine Doubletten“ markieren
        QSet<QString> ign{ Duplicates::pairKey(p1, p2) };
        CHECK(Duplicates::saveIgnored(ign) && Duplicates::loadIgnored() == ign, "Ausnahmen speichern");
        g = Duplicates::find(db.summaries(), Duplicates::loadIgnored());
        CHECK(g.size() == 2, "markiertes Paar wird nicht mehr gemeldet");
        // zusammenführen
        Recipe keep, o1, o2;
        db.load(k1, &keep);
        db.load(k2, &o1);
        db.load(k3, &o2);
        keep.tags.clear();
        o1.tags = QStringList{ QStringLiteral("backen"), QStringLiteral("omas rezepte") };
        const QStringList merged = Duplicates::mergeInto(keep, { o1, o2 });
        CHECK(keep.favorite && !keep.image.isEmpty() && keep.hasTag(QStringLiteral("omas rezepte")) && merged.size() >= 3,
              "Zusammenführen: Favorit, Bild, Tags übernommen");
        out << "  Gruppen: " << g.size() << ", übernommen: " << merged.join(QStringLiteral("; ")) << "\n";
        db.close();
    }

    out << "\nNetzwerkscanner (eSCL):\n";
    {
        CHECK(Escl::baseUrl(QStringLiteral("192.168.178.101")).toString() == QStringLiteral("http://192.168.178.101/eSCL"), "eSCL-Adresse aus IP");
        CHECK(Escl::baseUrl(QStringLiteral("https://drucker.fritz.box/eSCL/")).toString() == QStringLiteral("https://drucker.fritz.box/eSCL"),
              "eSCL-Adresse aus URL");
        const QByteArray capsXml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?><scan:ScannerCapabilities xmlns:scan=\"http://schemas.hp.com/imaging/escl/2011/05/03\" "
            "xmlns:pwg=\"http://www.pwg.org/schemas/2010/12/sm\"><pwg:Version>2.63</pwg:Version><pwg:MakeAndModel>EPSON ET-2870 Series</pwg:MakeAndModel>"
            "<scan:Platen><scan:PlatenInputCaps><scan:MaxWidth>2550</scan:MaxWidth><scan:MaxHeight>3508</scan:MaxHeight>"
            "<scan:SettingProfiles><scan:SettingProfile><scan:ColorModes><scan:ColorMode>BlackAndWhite1</scan:ColorMode><scan:ColorMode>Grayscale8</scan:ColorMode>"
            "<scan:ColorMode>RGB24</scan:ColorMode></scan:ColorModes><scan:DocumentFormats><pwg:DocumentFormat>application/pdf</pwg:DocumentFormat>"
            "<pwg:DocumentFormat>image/jpeg</pwg:DocumentFormat><scan:DocumentFormatExt>image/jpeg</scan:DocumentFormatExt></scan:DocumentFormats>"
            "<scan:SupportedResolutions><scan:DiscreteResolutions><scan:DiscreteResolution><scan:XResolution>100</scan:XResolution><scan:YResolution>100</scan:YResolution></scan:DiscreteResolution>"
            "<scan:DiscreteResolution><scan:XResolution>200</scan:XResolution><scan:YResolution>200</scan:YResolution></scan:DiscreteResolution>"
            "<scan:DiscreteResolution><scan:XResolution>300</scan:XResolution><scan:YResolution>300</scan:YResolution></scan:DiscreteResolution>"
            "<scan:DiscreteResolution><scan:XResolution>600</scan:XResolution><scan:YResolution>600</scan:YResolution></scan:DiscreteResolution>"
            "</scan:DiscreteResolutions></scan:SupportedResolutions></scan:SettingProfile></scan:SettingProfiles></scan:PlatenInputCaps></scan:Platen>"
            "</scan:ScannerCapabilities>";
        const Escl::Capabilities caps = Escl::parseCapabilities(capsXml);
        CHECK(caps.makeAndModel == QStringLiteral("EPSON ET-2870 Series") && caps.version == QStringLiteral("2.63") && caps.resolutions.size() == 4
                  && caps.colorModes.contains(QStringLiteral("RGB24")) && Escl::chooseFormat(caps) == QStringLiteral("image/jpeg"),
              "eSCL-Fähigkeiten lesen");
        CHECK(Escl::chooseResolution(caps, 300) == 300 && Escl::chooseResolution(caps, 250) == 300, "Auflösung wählen");
        const QByteArray settings = Escl::scanSettings(caps, true, 300);
        CHECK(settings.contains("<scan:ColorMode>RGB24</scan:ColorMode>") && settings.contains("<pwg:DocumentFormat>image/jpeg")
                  && settings.contains("<pwg:InputSource>Platen</pwg:InputSource>"),
              "ScanSettings");

        // kleiner eSCL-Server: Fähigkeiten, Auftrag, einmal „noch nicht fertig“ (503), dann das Bild
        QImage page(850, 1170, QImage::Format_RGB32);
        page.fill(Qt::white);
        QByteArray jpeg;
        {
            QBuffer b(&jpeg);
            b.open(QIODevice::WriteOnly);
            page.save(&b, "JPEG");
        }
        QTcpServer server;
        server.listen(QHostAddress::LocalHost);
        int busyOnce = 1;
        QByteArray postedBody;
        QObject::connect(&server, &QTcpServer::newConnection, [&] {
            QTcpSocket *sock = server.nextPendingConnection();
            auto buf = std::make_shared<QByteArray>();
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [&, sock, buf] {
                *buf += sock->readAll();
                const int he = int(buf->indexOf("\r\n\r\n"));
                if (he < 0) return;
                const QByteArray head = buf->left(he);
                int len = 0;
                for (const QByteArray &l : head.split('\n'))
                    if (l.toLower().startsWith("content-length:")) len = l.mid(15).trimmed().toInt();
                if (buf->size() < he + 4 + len) return;
                const QByteArray body = buf->mid(he + 4, len);
                buf->remove(0, he + 4 + len);
                QByteArray status = "200 OK", type = "text/xml", answer, extra;
                if (head.startsWith("GET /eSCL/ScannerCapabilities")) {
                    answer = capsXml;
                } else if (head.startsWith("POST /eSCL/ScanJobs")) {
                    postedBody = body;
                    status = "201 Created";
                    extra = "Location: http://127.0.0.1:" + QByteArray::number(server.serverPort()) + "/eSCL/ScanJobs/42\r\n";
                } else if (head.startsWith("GET /eSCL/ScanJobs/42/NextDocument")) {
                    if (busyOnce-- > 0) status = "503 Service Unavailable";
                    else {
                        type = "image/jpeg";
                        answer = jpeg;
                    }
                } else {
                    status = "404 Not Found";
                }
                sock->write("HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\n" + extra + "Content-Length: " + QByteArray::number(answer.size())
                            + "\r\n\r\n" + answer);
            });
        });
        const QString addr = QStringLiteral("127.0.0.1:%1").arg(server.serverPort());
        Escl::Scanner sc;
        QEventLoop loop;
        QString model, err;
        bool ok = false;
        QObject::connect(&sc, &Escl::Scanner::checked, &loop, [&](bool o, const QString &m, const QString &e) {
            ok = o;
            model = m;
            err = e;
            loop.quit();
        });
        sc.check(addr);
        QTimer::singleShot(10000, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(ok && model == QStringLiteral("EPSON ET-2870 Series"), "eSCL: Verbindung prüfen " + err);
        QImage got;
        QObject::connect(&sc, &Escl::Scanner::finished, &loop, [&](const QImage &img) {
            got = img;
            loop.quit();
        });
        QObject::connect(&sc, &Escl::Scanner::failed, &loop, [&](const QString &e) {
            err = e;
            loop.quit();
        });
        sc.scan(addr, true, 300);
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(got.size() == page.size(), "eSCL: Seite gescannt (mit 503-Wartezeit) " + err);
        CHECK(postedBody.contains("<scan:XResolution>300</scan:XResolution>") && postedBody.contains("<pwg:Version>2.63</pwg:Version>"),
              "eSCL: Auftrag mit 300 dpi");
        // nicht erreichbare Adresse
        bool failedOk = false;
        Escl::Scanner bad;
        QObject::connect(&bad, &Escl::Scanner::checked, &loop, [&](bool o, const QString &, const QString &e) {
            failedOk = !o && !e.isEmpty();
            loop.quit();
        });
        bad.check(QStringLiteral("127.0.0.1:1"));
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(failedOk, "eSCL: Fehlermeldung bei falscher Adresse");
        out << "  eSCL-Testserver: " << model << ", Bild " << got.width() << "×" << got.height() << "\n";
    }

    // ---- eigene Lebensmittel: fehlende Zutaten, Energie aus Nährstoffen
    out << "\n== Eigene Lebensmittel / fehlende Zutaten ==\n";
    {
        Nutrients n;
        n.fat = 10; n.carbs = 20; n.protein = 5; n.fiber = 2;
        CHECK(std::fabs(Nutrition::energyFromMacros(n) - 194) < 1e-9, "Energie aus Nährstoffen");
        FoodTable &ft = FoodTable::instance();
        ft.removeUserFood(QStringLiteral("u_buttaris_test"));
        Recipe r;
        r.title = QStringLiteral("Testkuchen");
        r.servings = 4;
        r.ingredients = IngredientParser::parseText(QStringLiteral("200 g Mehl\n100 g Buttaris Test\n50 g Buttaris Test, zerlassen\n1 Pck. Zauberpulver Xyz"));
        Nutrition::analyze(r);
        auto miss = Nutrition::missingFoods({ r });
        CHECK(miss.size() == 2 && miss.first().count == 2 && miss.first().name.startsWith(QStringLiteral("Buttaris")), "fehlende Zutaten gruppiert");
        const QString normXyz = FoodTable::normalize(QStringLiteral("Zauberpulver Xyz"));
        CHECK(Nutrition::missingFoods({ r }, { normXyz }).size() == 1, "ausgeblendete Zutat");
        Food f;
        f.key = QStringLiteral("u_buttaris_test");
        f.name = QStringLiteral("Buttaris Test");
        f.category = QStringLiteral("fett");
        f.per100.kcal = 900; f.per100.fat = 99.8;
        f.aliases = QStringList{ QStringLiteral("buttaris test") };
        f.source = QStringLiteral("eigene Eingabe");
        const QString key = ft.saveUserFood(f);
        CHECK(key == QLatin1String("u_buttaris_test"), "saveUserFood gibt Schlüssel zurück");
        Nutrition::analyze(r);
        CHECK(Nutrition::missingFoods({ r }).size() == 1, "nach dem Anlegen nur noch eine fehlende Zutat");
        CHECK(std::fabs(r.nutrition.total.kcal - (200 * 3.4 + 150 * 9.0)) < 40, "kcal mit eigenem Lebensmittel " + QString::number(r.nutrition.total.kcal));

        // ---- Rezeptpaket: Hin und zurück
        out << "\n== Rezeptpaket (.vmpack) ==\n";
        r.id = Recipe::newId();
        r.favorite = true;
        r.image = QStringLiteral("iVBORw0KGgo=");
        ft.learn(QStringLiteral("Zauberpulver Xyz"), QStringLiteral("zucker"));
        Nutrition::analyze(r);
        Recipe r2;
        r2.id = Recipe::newId();
        r2.title = QStringLiteral("Zweites Rezept – Ümlaut");
        r2.ingredients = IngredientParser::parseText(QStringLiteral("1 l Milch"));
        Nutrition::analyze(r2);
        RecipePackage::Options o;
        o.name = QStringLiteral("Testsammlung");
        o.author = QStringLiteral("Tester");
        int foods = 0;
        const QByteArray zip = RecipePackage::build({ r, r2 }, o, &foods);
        CHECK(foods == 1, "Paket: ein eigenes Lebensmittel");
        RecipePackage::Content c;
        QString err;
        CHECK(RecipePackage::parse(zip, &c, &err), "Paket lesen: " + err);
        CHECK(c.recipes.size() == 2 && c.name == QLatin1String("Testsammlung") && c.author == QLatin1String("Tester"), "Paket: Kopfdaten und Rezepte");
        bool found = false;
        for (const Recipe &x : c.recipes)
            if (x.title == r.title) {
                found = true;
                CHECK(!x.favorite && x.image == r.image && x.ingredients.size() == 4, "Paket: Favorit entfernt, Foto und Zutaten erhalten");
            }
        CHECK(found, "Paket: Rezept wiedergefunden");
        CHECK(c.foods.size() == 1 && c.foods.first().key == QLatin1String("u_buttaris_test") && c.foods.first().source.contains(QStringLiteral("Rezeptpaket")),
              "Paket: Lebensmittel mit Herkunft");
        CHECK(c.learned.value(normXyz) == QLatin1String("zucker"), "Paket: gelernte Zuordnung");
        const auto files = RecipePackage::unzip(zip, &err);
        CHECK(files.contains(QStringLiteral("viviameals-paket.json")) && files.size() == 4, "Paket: Dateien im Archiv");
        for (auto it = files.begin(); it != files.end(); ++it)
            CHECK(!it.key().contains(QStringLiteral("profil")) && !it.key().contains(QStringLiteral("tagebuch")) && !it.key().contains(QStringLiteral("plan")),
                  "Paket ohne Benutzerdaten: " + it.key());
        // ohne Fotos, ohne Lebensmittel
        o.images = false;
        o.foods = false;
        RecipePackage::parse(RecipePackage::build({ r }, o), &c, &err);
        CHECK(c.recipes.size() == 1 && c.recipes.first().image.isEmpty() && c.foods.isEmpty() && c.learned.isEmpty(), "Paket ohne Fotos/Lebensmittel");
        // beschädigtes Paket
        QByteArray broken = zip;
        broken[200] = char(broken[200] ^ 0x55);
        CHECK(!RecipePackage::parse(broken, &c, &err) && !err.isEmpty(), "beschädigtes Paket erkannt: " + err);
        CHECK(!RecipePackage::parse(QByteArray("kein zip"), &c, &err), "kein ZIP erkannt");
        // Empfänger: Lebensmittel übernehmen, vorhandene nicht überschreiben
        RecipePackage::parse(zip, &c, &err);
        ft.removeUserFood(QStringLiteral("u_buttaris_test"));
        ft.learn(QStringLiteral("Zauberpulver Xyz"), QString());
        int learned = 0;
        CHECK(RecipePackage::importFoods(c, &learned) == 1 && learned == 1, "Lebensmittel und Zuordnung übernommen");
        CHECK(RecipePackage::importFoods(c, &learned) == 0 && learned == 0, "zweites Mal nichts doppelt");
        // mit Unzip-Programm lesbar?
        QTemporaryDir td;
        QFile zf(td.filePath(QStringLiteral("t.vmpack")));
        zf.open(QIODevice::WriteOnly);
        zf.write(zip);
        zf.close();
        if (!QStandardPaths::findExecutable(QStringLiteral("unzip")).isEmpty()) {
            const int rc = QProcess::execute(QStringLiteral("unzip"), { QStringLiteral("-tq"), zf.fileName() });
            CHECK(rc == 0, "unzip -t akzeptiert das Paket");
        }
        ft.removeUserFood(QStringLiteral("u_buttaris_test"));
        ft.learn(QStringLiteral("Zauberpulver Xyz"), QString());
        out << "  Paket: " << zip.size() << " Bytes, " << files.size() << " Dateien\n";
    }

    // ---- LaTeX: Kapitel, Master-Dokument, Eintragen, Stichwörter, Quelle
    out << "\nLaTeX:\n";
    {
        Recipe r;
        r.id = Recipe::newId();
        r.title = QStringLiteral("Äpfel im Schlafrock");
        r.servings = 4;
        r.source = QStringLiteral("Gustav Knuth");
        {
            QImage photo(320, 240, QImage::Format_RGB32);
            photo.fill(QColor(QStringLiteral("#1474BC")));
            QByteArray b;
            QBuffer buf(&b);
            buf.open(QIODevice::WriteOnly);
            photo.save(&buf, "PNG");
            r.image = QString::fromLatin1(b.toBase64());
        }
        r.ingredients = IngredientParser::parseText(QStringLiteral("4 Äpfel\n1 Pck. Blätterteig\n50 g Rosinen \"Sultaninen\"\nSalz"));
        r.instructions = QStringLiteral("Backofen auf 200° C vorheizen. Äpfel schälen & entkernen.\n\nIm Teig 25 Minuten backen – fertig!");
        Nutrition::analyze(r);
        LatexExport::Options o;
        QString ch = LatexExport::toLatex(r, o);
        CHECK(o.mode == LatexExport::Mode::Chapter && !ch.contains(QStringLiteral("\\documentclass")) && ch.contains(QStringLiteral("\\chapter{Äpfel im Schlafrock}"))
                  && ch.indexOf(QStringLiteral("\\clearpage")) < ch.indexOf(QStringLiteral("\\chapter{")) && ch.indexOf(QStringLiteral("\\clearpage")) >= 0,
              "Kapitel ist Vorgabe");
        CHECK(!ch.contains(QStringLiteral("Gustav Knuth")), "Quelle standardmäßig unterdrückt");
        CHECK(ch.contains(QStringLiteral("\\index{apfel im schlafrock@Äpfel im Schlafrock}")) && ch.contains(QStringLiteral("\\index{blatterteig@Blätterteig!apfel im schlafrock@Äpfel im Schlafrock}"))
                  && !ch.contains(QStringLiteral("\\index{salz")),
              "Stichwörter mit deutscher Sortierung");
        CHECK(ch.contains(QStringLiteral("\\markright{Zutaten}")), "Abschnitt für die Kopfzeile");
        o.source = true;
        CHECK(LatexExport::toLatex(r, o).contains(QStringLiteral("Gustav Knuth")), "Quelle auf Wunsch");
        CHECK(LatexExport::indexEntry(QStringLiteral("Mehl \"Typ 405\" | fein!")).contains(QStringLiteral("\"|")), "makeindex-Zeichen maskiert");
        QTemporaryDir td;
        if (qEnvironmentVariableIsSet("VIVIA_TEX_KEEP")) td.setAutoRemove(false);
        const QString dir = td.path();
        if (qEnvironmentVariableIsSet("VIVIA_TEX_KEEP")) out << "  LaTeX-Testordner: " << dir << "\n";
        QDir().mkpath(dir + QStringLiteral("/rezepte"));
        o.source = false;
        for (int cls = 0; cls < 2; ++cls) {
            LatexExport::MasterOptions m;
            m.docClass = cls ? LatexExport::DocClass::Book : LatexExport::DocClass::ScrBook;
            o.docClass = m.docClass;
            m.title = QStringLiteral("Omas Küche");
            m.subtitle = QStringLiteral("Süßes & Herzhaftes");
            m.author = QStringLiteral("Micha B.");
            QImage bg(400, 560, QImage::Format_RGB32);
            bg.fill(QColor(QStringLiteral("#E0620D")));
            bg.save(dir + QStringLiteral("/bg.png"));
            m.halfTitleImage = dir + QStringLiteral("/bg.png");
            if (cls == 1) {
                m.titleColor = QStringLiteral("#B22222");
                m.subtitleColor = QStringLiteral("#1474BC");
                // wie im Beispiel des Nutzers: Bild frei auf der Titelseite, 139,9 mm breit, links 46,4 mm, 60,5 mm hoch
                m.bgTarget = LatexExport::MasterOptions::BgTarget::TitlePage;
                m.bgPlacement = LatexExport::MasterOptions::BgPlacement::Free;
                m.bgWidthMm = 139.9;
                m.bgLeftMm = 46.4;
                m.bgBottomMm = 60.5;
                QImage shot(500, 300, QImage::Format_RGB32);
                shot.fill(Qt::white);
                QPainter pt(&shot);
                pt.fillRect(40, 30, 400, 200, QColor(QStringLiteral("#1474BC")));
                pt.end();
                shot.save(dir + QStringLiteral("/shot.png"));
                m.halfTitleImage = dir + QStringLiteral("/shot.png");
                const QImage trimmed = LatexExport::trimWhite(shot);
                CHECK(trimmed.size() == QSize(400, 200), "weißen Rand abschneiden");
            }
            const QString master = QStringLiteral("%1/kochbuch%2.tex").arg(dir).arg(cls);
            // scrbook: Rezept als \section im Themen-Kapitel „Nachtisch“, Hintergrundbild zugeschnitten
            o.heading = cls == 0 ? LatexExport::Heading::Section : LatexExport::Heading::Chapter;
            if (cls == 0) {
                m.firstChapter = QStringLiteral("Nachtisch");
                m.bgCrop = QRectF(0.1, 0.1, 0.8, 0.8);
                m.titleImageWidthMm = 80;
                m.titleImageGapAboveMm = 20;
                m.titleImageGapBelowMm = 12.5;
            }
            const QString recipeFile = dir + QStringLiteral("/rezepte/aepfel.tex");
            o.imagePrefix = QStringLiteral("rezepte/");
            CHECK(LatexExport::exportRecipe(r, recipeFile, o), "Kapitel schreiben");
            QString err;
            QFile::remove(dir + QStringLiteral("/vorwort.tex"));   // jede Klasse schreibt ihr eigenes Vorwort
            CHECK(LatexExport::writeMaster(master, m, {}, &err), "Master schreiben " + err);
            const QString in = LatexExport::relativeInput(master, recipeFile);
            CHECK(in == QLatin1String("rezepte/aepfel"), "relativer Pfad " + in);
            bool already = false;
            CHECK(LatexExport::addToMaster(master, in, &err, &already) && !already, "eintragen " + err);
            CHECK(LatexExport::addToMaster(master, in, &err, &already) && already, "nicht doppelt eintragen");
            QFile mf(master);
            mf.open(QIODevice::ReadOnly);
            const QString mt = QString::fromUtf8(mf.readAll());
            CHECK(mt.indexOf(QStringLiteral("\\input{rezepte/aepfel}")) < mt.indexOf(LatexExport::masterMarker()) && mt.count(QStringLiteral("\\input{rezepte/aepfel}")) == 1,
                  "Eintrag vor der Marke");
            if (cls == 1)
                CHECK(mt.contains(QStringLiteral("\\BindungsHSpace{46.4mm}")) && mt.contains(QStringLiteral("\\raisebox{60.5mm}"))
                          && mt.contains(QStringLiteral("width=139.9mm]{titelseite-hintergrund}")) && mt.contains(QStringLiteral("\\setlength{\\vmBindekorrektur}{12mm}"))
                          && mt.indexOf(QStringLiteral("titelseite-hintergrund")) > mt.indexOf(QStringLiteral("Titelseite")),
                      "frei positioniertes Bild auf der Titelseite");
            if (cls == 0) CHECK(mt.contains(QStringLiteral("\\chapter{Nachtisch}\n\\input{rezepte/aepfel}")), "Themen-Kapitel im neuen Master");
            {
                QFile vf(dir + QStringLiteral("/vorwort.tex"));
                vf.open(QIODevice::ReadOnly);
                const QString vt = QString::fromUtf8(vf.readAll());
                CHECK(vt.contains(QStringLiteral("Lorem Ipsu verum saudumm")) && (cls ? vt.contains(QStringLiteral("\\chapter*{Vorwort}")) : vt.contains(QStringLiteral("\\addchap{Vorwort}")))
                          && mt.indexOf(QStringLiteral("\\input{vorwort}")) < mt.indexOf(QStringLiteral("\\mainmatter")) && mt.indexOf(QStringLiteral("\\input{vorwort}")) > 0,
                      "Vorwort vor \\mainmatter");
            }
            if (cls == 0)
                CHECK(mt.contains(QStringLiteral("\\vspace{20mm}\n\\setlength{\\vmTitelbildBreite}{80mm}")) && mt.contains(QStringLiteral("keepaspectratio]{titelbild}"))
                          && mt.contains(QStringLiteral("\\vspace{12.5mm}\n{\\large Micha B.")) && QFileInfo::exists(dir + QStringLiteral("/titelbild.png")),
                      "Schmutztitelbild auch auf der Titelseite");
            else
                CHECK(!mt.contains(QStringLiteral("{titelbild}")), "kein zusätzliches Titelbild bei Hintergrund auf der Titelseite");
            CHECK(mt.contains(cls ? QStringLiteral("\\definecolor{vmTitel}{HTML}{B22222}") : QStringLiteral("\\definecolor{vmTitel}{HTML}{000000}"))
                      && mt.contains(QStringLiteral("\\vmSchatten{vmTitel}{Omas Küche}")) && mt.contains(QStringLiteral("\\vmSchatten{vmUntertitel}{Süßes \\& Herzhaftes}"))
                      && mt.contains(QStringLiteral("\\color{vmSchatten}")),
                  "Titelfarben und Schatten");
            CHECK(mt.contains(QStringLiteral("\\date{}")) && mt.contains(cls ? QStringLiteral("titelseite-hintergrund") : QStringLiteral("schmutztitel-hintergrund")) && mt.contains(QStringLiteral("\\printindex"))
                      && mt.contains(QStringLiteral("\\input{glossar}")) && mt.contains(cls ? QStringLiteral("bindingoffset=12mm") : QStringLiteral("BCOR=12mm")),
                  "Master-Inhalt");
            // optional übersetzen (latexmk vorhanden und VIVIA_TEX_TEST gesetzt)
            if (qEnvironmentVariableIsSet("VIVIA_TEX_TEST") && !QStandardPaths::findExecutable(QStringLiteral("latexmk")).isEmpty()) {
                QStringList engines{ QStringLiteral("-pdf") };
                if (qEnvironmentVariableIsSet("VIVIA_TEX_LUA")) engines << QStringLiteral("-lualatex");   // braucht OpenType-Latin-Modern
                for (const QString &engine : engines) {
                    QProcess p;
                    p.setWorkingDirectory(dir);
                    p.start(QStringLiteral("latexmk"), { engine, QStringLiteral("-interaction=nonstopmode"), QStringLiteral("-halt-on-error"), QFileInfo(master).fileName() });
                    p.waitForFinished(240000);
                    CHECK(p.exitCode() == 0, QStringLiteral("latexmk %1 %2").arg(engine, master) + QString::fromLocal8Bit(p.readAllStandardOutput().right(1500)));
                    const QString pdf = QFileInfo(master).completeBaseName() + QStringLiteral(".pdf");
                    if (engine == QLatin1String("-pdf")) {
                        QFile::remove(QStringLiteral("/tmp/kochbuch-test%1.pdf").arg(cls));
                        QFile::copy(QDir(dir).filePath(pdf), QStringLiteral("/tmp/kochbuch-test%1.pdf").arg(cls));
                    }
                    QProcess::execute(QStringLiteral("latexmk"), { QStringLiteral("-C"), QStringLiteral("-cd"), master });
                }
                out << "  " << QFileInfo(master).fileName() << " übersetzt (" << engines.join(QStringLiteral(", ")) << ")\n";
            }
        }
    }

    // ---- LaTeX: Rezepte als \section in Themen-Kapiteln, Hintergrundbild-Zuschnitt
    out << "\nLaTeX-Themenkapitel:\n";
    {
        QTemporaryDir td;
        const QString master = td.filePath(QStringLiteral("buch.tex"));
        LatexExport::MasterOptions m;
        m.title = QStringLiteral("Test");
        m.firstChapter = QStringLiteral("Suppen & Eintöpfe");
        QString err;
        CHECK(LatexExport::writeMaster(master, m, { QStringLiteral("rezepte/linsensuppe") }, &err), "Master " + err);
        bool already = false, created = false;
        CHECK(LatexExport::addToMaster(master, QStringLiteral("rezepte/gulasch"), &err, &already, QStringLiteral("Hauptgerichte"), &created) && created,
              "neues Themen-Kapitel");
        CHECK(LatexExport::addToMaster(master, QStringLiteral("rezepte/erbsensuppe"), &err, &already, QStringLiteral("suppen & eintöpfe"), &created) && !created,
              "vorhandenes Kapitel (Groß/klein egal)");
        CHECK(LatexExport::addToMaster(master, QStringLiteral("rezepte/rouladen"), &err, &already, QStringLiteral("Hauptgerichte"), &created) && !created,
              "zweites Rezept im Kapitel");
        QFile f(master);
        f.open(QIODevice::ReadOnly);
        const QString t = QString::fromUtf8(f.readAll());
        const int suppen = t.indexOf(QStringLiteral("\\chapter{Suppen \\& Eintöpfe}")), linsen = t.indexOf(QStringLiteral("rezepte/linsensuppe")),
                  erbsen = t.indexOf(QStringLiteral("rezepte/erbsensuppe")), haupt = t.indexOf(QStringLiteral("\\chapter{Hauptgerichte}")),
                  gulasch = t.indexOf(QStringLiteral("rezepte/gulasch")), rouladen = t.indexOf(QStringLiteral("rezepte/rouladen")),
                  marker = t.indexOf(LatexExport::masterMarker());
        CHECK(suppen >= 0 && suppen < linsen && linsen < erbsen && erbsen < haupt && haupt < gulasch && gulasch < rouladen && rouladen < marker,
              "Reihenfolge im Master");
        CHECK(LatexExport::masterChapters(t) == QStringList({ QStringLiteral("Suppen & Eintöpfe"), QStringLiteral("Hauptgerichte") }), "Kapitel lesen");
        Recipe r;
        r.title = QStringLiteral("Kartoffelsuppe");
        r.tags = QStringList{ QStringLiteral("vegetarisch") };
        CHECK(LatexExport::suggestChapter(r) == QStringLiteral("Suppen"), "Kapitelvorschlag Suppe");
        r.title = QStringLiteral("Mousse au Chocolat");
        r.tags = QStringList{ QStringLiteral("desserts") };
        CHECK(LatexExport::suggestChapter(r) == QStringLiteral("Nachtisch"), "Kapitelvorschlag Nachtisch");
        LatexExport::Options o;
        o.heading = LatexExport::Heading::Section;
        const QString sec = LatexExport::toLatex(r, o);
        CHECK(sec.contains(QStringLiteral("\\ifnum\\value{section}>0 \\clearpage\\fi\n\\section{Mousse au Chocolat}")) && sec.contains(QStringLiteral("\\subsection*{Zubereitung}"))
                  && !sec.contains(QStringLiteral("\\chapter")) && !sec.contains(QStringLiteral("\\markright")),
              "Rezept als \\section");
        // Hintergrundbild: drehen, zuschneiden, Breite begrenzen
        QImage img(400, 200, QImage::Format_RGB32);
        img.fill(Qt::red);
        LatexExport::MasterOptions bm;
        bm.bgPlacement = LatexExport::MasterOptions::BgPlacement::Free;
        bm.bgTrim = false;
        bm.bgRotation = 90;
        bm.bgCrop = QRectF(0, 0.5, 1, 0.5);
        const QImage pb = LatexExport::prepareBackground(img, bm);
        CHECK(pb.size() == QSize(200, 200), "drehen und zuschneiden " + QString::number(pb.width()) + "x" + QString::number(pb.height()));
        bm.bgLeftMm = 40;
        bm.bindingMm = 12;
        CHECK(std::fabs(LatexExport::maxBackgroundWidth(bm, 0.5) - 158) < 0.01, "maximale Breite (frei)");
        bm.bgBottomMm = 250;   // nur noch 47 mm Höhe frei
        CHECK(std::fabs(LatexExport::maxBackgroundWidth(bm, 1.0) - 47) < 0.01, "maximale Breite durch Höhe begrenzt");
    }

    // ---- Celsius-Schreibweise
    out << "\nCelsius:\n";
    {
        const QList<QPair<QString, QString>> cases = {
            { QStringLiteral("bei 200GradC backen"), QStringLiteral("bei 200° C backen") },
            { QStringLiteral("200 Grad C"), QStringLiteral("200° C") },
            { QStringLiteral("auf 180-200 GRADC."), QStringLiteral("auf 180-200° C.") },
            { QStringLiteral("175 Grad Celsius (Umluft 160GradC)"), QStringLiteral("175° C (Umluft 160° C)") },
            { QStringLiteral("200 °C, 220°C, 90ºC"), QStringLiteral("200° C, 220° C, 90° C") },
            { QStringLiteral("200° C bleibt"), QStringLiteral("200° C bleibt") },
            { QStringLiteral("um 90 Grad drehen, 3 Grad Celsiustemperatur"), QStringLiteral("um 90 Grad drehen, 3 Grad Celsiustemperatur") },
            { QStringLiteral("2 Gradcakes"), QStringLiteral("2 Gradcakes") },
        };
        for (const auto &c : cases) {
            const QString got = Units::normalizeCelsius(c.first);
            CHECK(got == c.second, c.first + " → " + got);
        }
        CHECK(Units::convertTextMeasures(QStringLiteral("Bake at 350 F")) == QStringLiteral("Bake at 175° C"), "Fahrenheit → ° C");
        const Importers::Result res = Importers::parseRezKonv(QStringLiteral(
            "=========== REZKONV-Rezept - RezkonvSuite v1.4\n\n     Titel: Testauflauf\n Kategorien: Auflauf\n     Menge: 2 Portionen\n\n"
            "      500 g  Kartoffeln\n\nIm Ofen bei 200GradC 30 Minuten backen.\n\n=====\n"));
        CHECK(res.recipes.size() == 1 && res.recipes.first().instructions.contains(QStringLiteral("bei 200° C 30 Minuten")),
              "RezKonv-Import: " + (res.recipes.isEmpty() ? QString() : res.recipes.first().instructions));
    }

    // ---- Open Food Facts
    out << "\nOpen Food Facts:\n";
    {
        using namespace OpenFoodFacts;
        CHECK(validGtin(QStringLiteral("3017620422003")) && validGtin(QStringLiteral("96385074")) && validGtin(QStringLiteral("036000291452")),
              "GTIN gültig (EAN-13, EAN-8, UPC-A)");
        CHECK(!validGtin(QStringLiteral("3017620422004")), "falsche Prüfziffer");
        QString err;
        CHECK(normalizeBarcode(QStringLiteral(" 3 017620 422003 "), &err) == QLatin1String("3017620422003"), "Barcode mit Leerzeichen");
        CHECK(normalizeBarcode(QStringLiteral("12345"), &err).isEmpty() && err.contains(QStringLiteral("Ziffern")), "zu kurz: " + err);
        CHECK(normalizeBarcode(QStringLiteral("3017620422004"), &err).isEmpty() && err.contains(QStringLiteral("Prüfziffer")), "Prüfziffer: " + err);
        bool ml = false;
        CHECK(parseQuantity(QStringLiteral("6 x 125 g"), &ml) == 750 && !ml, "6 x 125 g");
        CHECK(parseQuantity(QStringLiteral("1,5 l"), &ml) == 1500 && ml, "1,5 l");
        CHECK(parseQuantity(QStringLiteral("0.5 kg")) == 500, "0.5 kg");
        CHECK(categoryFromTags({ QStringLiteral("en:spreads"), QStringLiteral("en:fats"), QStringLiteral("en:margarines") }) == QLatin1String("fett"), "Kategorie Fett");
        const QByteArray nutella = R"({"code":"3017620422003","status":1,"product":{"code":"3017620422003","product_name":"Nutella","product_name_de":"Nutella",
            "brands":"Ferrero,Nutella","quantity":"400 g","product_quantity":"400","product_quantity_unit":"g","serving_size":"15 g","serving_quantity":15,
            "categories_tags":["en:breakfasts","en:spreads","en:sweet-spreads","en:cocoa-and-hazelnuts-spreads","en:chocolate-spreads"],
            "nutriments":{"energy-kcal_100g":539,"energy-kj_100g":2252,"fat_100g":30.9,"saturated-fat_100g":10.6,"carbohydrates_100g":57.5,
            "sugars_100g":56.3,"fiber_100g":0,"proteins_100g":6.3,"salt_100g":0.107}}})";
        Product p;
        CHECK(parseProductReply(nutella, &p, &err), "Nutella lesen: " + err);
        CHECK(p.name == QLatin1String("Nutella") && p.brand == QLatin1String("Ferrero") && p.packageAmount == 400 && !p.perMl && p.servingGrams == 15,
              "Produktdaten");
        CHECK(std::fabs(p.per100.kcal - 539) < 1e-9 && std::fabs(p.per100.sugar - 56.3) < 1e-9 && std::fabs(p.per100.salt - 0.107) < 1e-9 && p.missing.isEmpty(),
              "Nährwerte je 100 g");
        // nur kJ und Natrium, Getränk in Litern, fehlende Ballaststoffe
        const QByteArray drink = R"({"status":1,"product":{"code":"4006381333931","product_name":"Apfelschorle","brands":"Test","quantity":"1 l",
            "categories_tags":["en:beverages"],"nutriments":{"energy_100g":105,"fat_100g":0,"carbohydrates_100g":"6,1","sugars_100g":6,"proteins_100g":0.1,"sodium_100g":0.004}}})";
        CHECK(parseProductReply(drink, &p, &err), "Schorle lesen");
        CHECK(p.perMl && p.packageAmount == 1000 && std::fabs(p.per100.kcal - 105 / 4.184) < 0.01 && std::fabs(p.per100.salt - 0.01) < 1e-9
                  && std::fabs(p.per100.carbs - 6.1) < 1e-9 && p.missing.contains(QStringLiteral("Ballaststoffe")) && p.category == QLatin1String("getraenk"),
              "kJ, Natrium, ml, Dezimalkomma, fehlende Werte");
        CHECK(!parseProductReply(R"({"code":"0000000000000","status":0,"status_verbose":"product not found"})", &p, &err) && err.contains(QStringLiteral("nicht erfasst")),
              "unbekanntes Produkt");
        const QList<Product> found = parseSearchReply(R"({"count":2,"products":[{"code":"1","product_name":"Buttaris","brands":"Tegut","quantity":"250 g",
            "nutriments":{"energy-kcal_100g":898,"fat_100g":99.8}},{"code":"","product_name":"ohne Code"}]})", &err);
        CHECK(found.size() == 1 && found.first().name == QLatin1String("Buttaris") && found.first().missing.contains(QStringLiteral("Salz")), "Suchergebnis");
        CHECK(productUrl(QStringLiteral("3017620422003")).toString().contains(QStringLiteral("/api/v2/product/3017620422003.json?fields=")), "Produkt-URL");
        CHECK(userAgent().startsWith("ViviaMeals/"), "User-Agent");

        // Abfrage gegen einen lokalen Testserver
        QTcpServer server;
        server.listen(QHostAddress::LocalHost);
        QByteArray lastPath, lastAgent;
        QObject::connect(&server, &QTcpServer::newConnection, [&] {
            QTcpSocket *sock = server.nextPendingConnection();
            auto buf = std::make_shared<QByteArray>();
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, &lastPath, &lastAgent, &nutella] {
                *buf += sock->readAll();
                const int he = int(buf->indexOf("\r\n\r\n"));
                if (he < 0) return;
                const QList<QByteArray> lines = buf->left(he).split('\n');
                lastPath = lines.first().split(' ').value(1);
                for (const QByteArray &l : lines)
                    if (l.toLower().startsWith("user-agent:")) lastAgent = l.mid(11).trimmed();
                QByteArray status = "200 OK", body;
                if (lastPath.startsWith("/api/v2/product/3017620422003")) body = nutella;
                else if (lastPath.startsWith("/api/v2/product/")) {
                    status = "404 Not Found";
                    body = R"({"status":0,"status_verbose":"product not found"})";
                } else if (lastPath.startsWith("/cgi/search.pl")) body = R"({"products":[{"code":"3017620422003","product_name":"Nutella","nutriments":{"energy-kcal_100g":539}}]})";
                sock->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size())
                            + "\r\nConnection: close\r\n\r\n" + body);
                sock->disconnectFromHost();
            });
        });
        qputenv("VIVIA_OFF_URL", QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()).toLatin1());
        Client client;
        QEventLoop loop;
        Product got;
        QString failure;
        QList<Product> results;
        QObject::connect(&client, &Client::productFound, &loop, [&](const Product &x) { got = x; loop.quit(); });
        QObject::connect(&client, &Client::failed, &loop, [&](const QString &e) { failure = e; loop.quit(); });
        QObject::connect(&client, &Client::searchFinished, &loop, [&](const QList<Product> &l) { results = l; loop.quit(); });
        auto run = [&] { QTimer::singleShot(10000, &loop, &QEventLoop::quit); loop.exec(); };
        client.lookup(QStringLiteral("3017620422003"));
        run();
        CHECK(got.name == QLatin1String("Nutella") && lastAgent.startsWith("ViviaMeals/"), "Abfrage über HTTP: " + failure);
        client.lookup(QStringLiteral("4006381333931"));
        run();
        CHECK(failure.contains(QStringLiteral("nicht erfasst")), "404 → nicht erfasst: " + failure);
        client.search(QStringLiteral("Nutella Ferrero"));
        run();
        CHECK(results.size() == 1 && lastPath.contains("search_terms=Nutella"), "Namenssuche über HTTP");
        qunsetenv("VIVIA_OFF_URL");
        out << "  " << got.name << " (" << got.brand << "), " << got.quantity << ": " << qRound(got.per100.kcal) << " kcal/100 g\n";
    }

    // ---------------------------------------------------------------- Laden ohne Foto, Sortierung, Index (Leistung)
    {
        out << "\n=== Textauszeichnung (Zubereitung) ===\n";
        {
            using namespace Markup;
            // alte Rezepte bleiben unverändert
            const QString legacy = "Zwiebeln würfeln.\nIn Butter anbraten.\n\nMit 5 * 3 cm Teig belegen.";
            CHECK(serialize(parse(legacy)) == legacy, "Altrezept unverändert: " + serialize(parse(legacy)));
            CHECK(toHtml(legacy) == "<p>Zwiebeln würfeln.<br/>In Butter anbraten.</p><p>Mit 5 * 3 cm Teig belegen.</p>", "Altrezept HTML: " + toHtml(legacy));
            // Auszeichnung
            const QString m = "Den **Teig** *kurz* __kneten__ und ***ruhen*** lassen.";
            CHECK(toHtml(m) == "<p>Den <b>Teig</b> <i>kurz</i> <u>kneten</u> und <b><i>ruhen</i></b> lassen.</p>", "HTML: " + toHtml(m));
            CHECK(serialize(parse(m)) == "Den **Teig** *kurz* __kneten__ und ***ruhen*** lassen.", "Rundreise: " + serialize(parse(m)));
            // Listen
            const QString l = "Vorbereitung:\n\n- Mehl\n- Zucker\n\n1. Rühren\n2. Backen\n\nGuten Appetit!";
            const QList<Block> bl = parse(l);
            CHECK(bl.size() == 6 && bl[1].kind == Block::Bullet && bl[3].kind == Block::Number && bl[4].number == 2, "Listen erkannt");
            CHECK(toHtml(l) == "<p>Vorbereitung:</p><ul><li>Mehl</li><li>Zucker</li></ul><ol><li>Rühren</li><li>Backen</li></ol><p>Guten Appetit!</p>",
                  "Listen HTML: " + toHtml(l));
            CHECK(serialize(bl) == l, "Listen Rundreise: " + serialize(bl));
            // importierte Schritte mit Leerzeilen → eine Liste
            CHECK(toHtml("1. Eins\n\n2. Zwei") == "<ol><li>Eins</li><li>Zwei</li></ol>", "Schritte als Liste");
            CHECK(toHtml("3. Drei\n4. Vier").startsWith("<ol start=\"3\">"), "Startnummer");
            // wörtliche Zeichen
            QList<Block> lit;
            Block b;
            b.runs << Run{ "2*3 und __init__ und - kein Punkt", false, false, false };
            lit << b;
            const QString ser = serialize(lit);
            QString back;
            for (const Run &r : parse(ser).value(0).runs) back += r.text;
            CHECK(back == "2*3 und __init__ und - kein Punkt" && parse(ser).value(0).runs.size() == 1, "Wörtliche Zeichen: " + ser + " → " + back);
            Block p2;
            p2.runs << Run{ "- sieht aus wie ein Punkt", false, false, false };
            Block p3;
            p3.runs << Run{ "1. sieht aus wie eine Nummer", false, false, false };
            const QString ser2 = serialize({ p2, p3 });
            CHECK(parse(ser2).size() == 2 && parse(ser2)[0].kind == Block::Paragraph && parse(ser2)[1].kind == Block::Paragraph
                      && parse(ser2)[0].runs.value(0).text == "- sieht aus wie ein Punkt" && parse(ser2)[1].runs.value(0).text == "1. sieht aus wie eine Nummer",
                  "Absatz, der wie eine Liste beginnt: " + ser2);
            // Leerraum am Rand formatierter Läufe
            Block w;
            w.runs << Run{ "Den ", false, false, false } << Run{ "Teig ", true, false, false } << Run{ "kneten", false, false, false };
            CHECK(serialize({ w }) == "Den **Teig** kneten", "Leerraum: " + serialize({ w }));
            // LaTeX und ODT
            const QString tex = toLatex(l, [](const QString &x) { return x; });
            CHECK(tex.contains("\\begin{itemize}\n\\item Mehl\n\\item Zucker\n\\end{itemize}") && tex.contains("\\begin{enumerate}"), "LaTeX-Listen");
            CHECK(toLatex(m, [](const QString &x) { return x; }).contains("\\textbf{Teig} \\emph{kurz} \\underline{kneten}"), "LaTeX-Format");
            const QString odt = toOdt(l + "\n\n**fett**", [](const QString &x) { return x.toHtmlEscaped(); }, "Text_20_body");
            CHECK(odt.contains("<text:list text:style-name=\"L_Punkt\"><text:list-item><text:p text:style-name=\"Text_20_body\">Mehl</text:p></text:list-item>")
                      && odt.contains("<text:span text:style-name=\"T_b\">fett</text:span>"),
                  "ODT");
            CHECK(toPlain(l).contains("\u2022 Mehl") && !toPlain(m).contains("*"), "Klartext");
        }

        out << "\n=== Saison-Tags ===\n";
        {
            auto mk = [](const QList<QPair<QString, double>> &items) {
                Recipe r;
                r.title = "Test";
                for (const auto &it : items) {
                    Ingredient i;
                    i.amount = it.second;
                    i.unit = "g";
                    i.name = it.first;
                    i.grams = it.second;
                    r.ingredients << i;
                }
                return r;
            };
            QStringList t = Season::suggestTags(mk({ { "weißer Spargel", 1000 }, { "Kartoffeln", 600 }, { "Butter", 50 }, { "Schinken", 200 } }));
            CHECK(t == QStringList{ "frühling" }, "Spargel: " + t.join(","));
            t = Season::suggestTags(mk({ { "Erdbeeren", 500 }, { "Sahne", 200 }, { "Zucker", 50 } }));
            CHECK(t.contains("sommer") && t.contains("frühling") == false, "Erdbeeren: " + t.join(","));
            t = Season::suggestTags(mk({ { "Grünkohl", 1000 }, { "Kartoffeln", 800 }, { "Pinkel", 300 }, { "Frühlingszwiebeln", 20 } }));
            CHECK(t == QStringList{ "winter" }, "Grünkohl: " + t.join(","));
            t = Season::suggestTags(mk({ { "Frühlingszwiebeln", 200 }, { "Eier", 300 }, { "Butter", 20 } }));
            CHECK(t == QStringList{ "ganzjährig" }, "Frühlingszwiebeln ganzjährig: " + t.join(","));
            t = Season::suggestTags(mk({ { "Hokkaido-Kürbis", 800 }, { "Zwiebel", 100 }, { "Gemüsebrühe", 500 } }));
            CHECK(t.contains("herbst"), "Kürbis: " + t.join(","));
            t = Season::suggestTags(mk({ { "Feldsalat", 200 }, { "Walnüsse", 50 } }));
            CHECK(t.contains("winter") && !t.contains("sommer"), "Feldsalat: " + t.join(","));
            t = Season::suggestTags(mk({ { "Kartoffeln", 800 }, { "Zwiebeln", 100 }, { "Speck", 100 } }));
            CHECK(t == QStringList{ "ganzjährig" }, "Bratkartoffeln: " + t.join(","));
            t = Season::suggestTags(mk({ { "Erbsen (TK)", 300 }, { "Tomaten aus der Dose", 400 }, { "Nudeln", 500 } }));
            CHECK(t.isEmpty(), "TK/Dose zählt nicht: " + t.join(","));
            t = Season::suggestTags(mk({ { "Mehl", 500 }, { "Zucker", 200 }, { "Eier", 200 }, { "Zitrone", 50 } }));
            CHECK(t.isEmpty(), "Kuchen mit Zitrone: " + t.join(","));
            t = Season::suggestTags(mk({ { "Paprikapulver", 5 }, { "Hähnchen", 600 }, { "Reis", 300 } }));
            CHECK(t.isEmpty(), "Paprikapulver ist kein Gemüse: " + t.join(","));
            CHECK(Season::monthsFor([] { Ingredient i; i.name = "Kürbiskerne"; return i; }()) == 0, "Kürbiskerne sind keine frische Ware");
            t = Season::suggestTags(mk({ { "Apfelsinen", 400 }, { "Zucker", 50 } }));
            CHECK(t.contains("winter"), "Apfelsine: " + t.join(","));
            Recipe r = mk({ { "Spargel", 500 } });
            r.addTag("winter");
            r.addTag("vegetarisch");
            Season::applyTags(r);
            CHECK(r.hasTag("frühling") && !r.hasTag("winter") && r.hasTag("vegetarisch"), "applyTags ersetzt nur Saison-Tags");
            CHECK(Season::seasonTagFor(QDate(2026, 11, 13)) == "herbst" && Season::seasonTagFor(QDate(2026, 12, 1)) == "winter"
                      && Season::seasonTagFor(QDate(2027, 2, 28)) == "winter" && Season::seasonTagFor(QDate(2027, 3, 1)) == "frühling"
                      && Season::seasonTagFor(QDate(2027, 6, 1)) == "sommer",
                  "Jahreszeit zum Datum");
            CHECK(Season::monthsText(Season::recipeMonths(mk({ { "Grünkohl", 500 } }))) == "Nov.–Feb.", "Monatstext: " + Season::monthsText(Season::recipeMonths(mk({ { "Grünkohl", 500 } }))));
        }

        out << "\n=== Fisch und Fleisch erkennen ===\n";
        {
            auto mk = [](const QStringList &names) {
                Recipe r;
                r.title = "Test";
                for (const QString &n : names) {
                    Ingredient i;
                    i.amount = 100;
                    i.unit = "g";
                    i.name = n;
                    r.ingredients << i;
                }
                return r;
            };
            const QStringList veg{ "Kartoffeln", "Zwiebeln", "Knoblauch", "Olivenöl", "Petersilie", "Eier", "Oliven", "Salz", "Pfeffer" };
            QStringList t = Nutrition::suggestTags(mk(QStringList{ "Bacalhau" } + veg));
            CHECK(t.contains("fisch") && !t.contains("vegetarisch"), "Bacalhau ist Fisch: " + t.join(","));
            t = Nutrition::suggestTags(mk(QStringList{ "Stockfisch, gewässert" } + veg));
            CHECK(t.contains("fisch") && !t.contains("vegetarisch"), "Stockfisch ist Fisch: " + t.join(","));
            t = Nutrition::suggestTags(mk(QStringList{ "Klippfisch" } + veg));
            CHECK(t.contains("fisch"), "Klippfisch ist Fisch");
            const Food *f = FoodTable::instance().match("Bacalao");
            CHECK(f && f->category == "fisch", "Bacalao in der Nährwerttabelle");
            // unbekannte Zutaten: am Namen erkennen
            t = Nutrition::suggestTags(mk(QStringList{ "Seeteufelmedaillons" } + veg));
            CHECK(t.contains("fisch") && !t.contains("vegetarisch"), "unbekannter Fisch: " + t.join(","));
            t = Nutrition::suggestTags(mk(QStringList{ "Wildschweinrücken" } + veg));
            CHECK(!t.contains("vegetarisch"), "unbekanntes Fleisch: " + t.join(","));
            t = Nutrition::suggestTags(mk(QStringList{ "Fleischtomaten" } + veg));
            CHECK(t.contains("vegetarisch"), "Fleischtomaten bleiben vegetarisch: " + t.join(","));
            t = Nutrition::suggestTags(mk(veg));
            CHECK(t.contains("vegetarisch"), "vegetarisch weiterhin erkannt");
        }

        out << "\n=== Schnelles Laden ===\n";
        QTemporaryDir tmpL;
        RecipeDb &db = RecipeDb::instance();
        CHECK(db.create(tmpL.filePath("l"), "Leicht"), "Datenbank");
        Recipe r;
        r.title = "Zwiebelkuchen";
        r.servings = 4;
        r.image = QString::fromLatin1(QByteArray(5000, 'A').toBase64());
        r.instructions = "Ein \"image\": \"x\" im Text darf nicht stören.";
        Ingredient z;
        z.amount = 500;
        z.unit = "g";
        z.name = "Zwiebeln";
        r.ingredients << z;
        db.save(r);
        Recipe b = r;
        b.id.clear();
        b.title = "Apfelstrudel";
        b.image.clear();
        db.save(b);
        Recipe light;
        bool had = false;
        CHECK(Recipe::loadWithoutImage(db.folder() + "/rezepte/" + r.id + ".vmr", &light, &had) && light.image.isEmpty() && had
                  && light.instructions == r.instructions && light.ingredients.size() == 1,
              "ohne Foto laden");
        light.title = "Zwiebelkuchen vom Blech";
        CHECK(db.saveLight(light), "leicht speichern");
        Recipe full;
        CHECK(db.load(r.id, &full) && full.image == r.image && full.title == "Zwiebelkuchen vom Blech", "Foto bleibt beim leichten Speichern erhalten");
        CHECK(db.summaries().value(0).title == "Apfelstrudel" && db.summaries().value(1).title.startsWith("Zwiebel"), "Liste nach Titeländerung sortiert");
        QFile::remove(db.folder() + "/index.json");
        db.open(db.folder());
        const RecipeSummary *s = db.summary(r.id);
        CHECK(s && s->hasImage && !db.summary(b.id)->hasImage && db.count() == 2, "Index ohne Fotos neu aufgebaut (hasImage stimmt)");
        // Treffer-Zwischenspeicher der Nährwerttabelle: gelernte Zuordnung wirkt sofort
        const Food *before = FoodTable::instance().match("Spezialzwiebeln");
        FoodTable::instance().learn("Spezialzwiebeln", "knoblauch");
        const Food *after = FoodTable::instance().match("Spezialzwiebeln");
        CHECK(after && after->key == "knoblauch" && (!before || before->key != "knoblauch"), "Zuordnung lernen leert den Zwischenspeicher");
        FoodTable::instance().learn("Spezialzwiebeln", QString());
        db.close();
    }

    // ---------------------------------------------------------------- Menüassistent
    {
        out << "\n=== Menüassistent ===\n";
        QTemporaryDir tmpM;
        RecipeDb &db = RecipeDb::instance();
        CHECK(db.create(tmpM.filePath("menu"), "Menüs"), "Menü-Datenbank");
        for (const QString &f : { QStringLiteral(":/samples/beispiele.rk"), QStringLiteral(":/samples/beispiele.mmf"), QStringLiteral(":/samples/gesund.rk"),
                                  QStringLiteral(":/samples/festlich.rk") })
            for (Recipe r : Importers::importFile(f, Importers::Format::Unknown).recipes) db.save(r);
        auto titleOf = [&](const QString &id) { const RecipeSummary *s = db.summary(id); return s ? s->title : QString("–"); };
        for (int courses : { 3, 4, 5 }) {
            Menu::Prefs p;
            p.courses = courses;
            p.character = Menu::Prefs::Character::Festive;
            Menu::Composer comp(db.summaries(), p, 42);
            const QList<Menu::Item> items = comp.propose();
            out << "  " << courses << " Gänge:";
            bool ok = items.size() == courses;
            for (const auto &it : items) {
                out << " [" << Menu::courseName(it.course) << ": " << titleOf(it.recipeId) << "]";
                ok &= !it.recipeId.isEmpty();
            }
            out << "\n";
            for (const QString &n : comp.notes(items)) out << "    " << n << "\n";
            CHECK(ok, QString("%1-Gänge-Menü vollständig").arg(courses));
            if (courses == 5) {
                CHECK(titleOf(items[1].recipeId).contains("suppe", Qt::CaseInsensitive) || titleOf(items[1].recipeId).contains("brühe", Qt::CaseInsensitive) || titleOf(items[1].recipeId).contains("soup", Qt::CaseInsensitive),
                      "Suppe an zweiter Stelle");
                const RecipeSummary *d = db.summary(items.last().recipeId);
                CHECK(d && (d->tags.contains("desserts") || d->tags.contains("süßspeise")), "Dessert am Schluss");
                // Hauptzutat nicht doppelt
                QStringList t;
                for (const auto &it : items) t << titleOf(it.recipeId);
                CHECK(!(t.filter("Lachs").size() > 1), "kein doppelter Lachs");
                // Gang ersetzen
                const QString alt = comp.alternative(items, 3);
                CHECK(!alt.isEmpty() && alt != items[3].recipeId, "anderer Vorschlag für den Hauptgang: " + titleOf(alt));
                const auto cands = comp.candidates(items, 4, 50);
                CHECK(!cands.isEmpty() && cands.first().score >= cands.last().score, QString("Kandidaten fürs Dessert: %1").arg(cands.size()));
            }
        }
        {
            Menu::Prefs p;
            p.courses = 4;
            p.diet = Menu::Prefs::Diet::Vegetarian;
            p.dessert = Menu::Prefs::Dessert::Chocolate;
            Menu::Composer comp(db.summaries(), p, 7);
            const auto items = comp.propose();
            bool veg = true;
            for (const auto &it : items) {
                const RecipeSummary *s = db.summary(it.recipeId);
                if (s && (s->tags.contains("fleischgerichte") || s->tags.contains("fisch"))) veg = false;
                out << "  vegetarisch: " << Menu::courseName(it.course) << ": " << titleOf(it.recipeId) << " – " << it.description << "\n";
            }
            CHECK(veg, "vegetarisches Menü ohne Fleisch und Fisch");
            CHECK(titleOf(items.last().recipeId).contains("Chocolat"), "Schokoladen-Dessert gewünscht");
        }
        {
            Menu::Prefs p;
            p.mainCourse = Menu::Prefs::Main::Fish;
            p.exclude = QStringList{ "ziegenkäse" };
            Menu::Composer comp(db.summaries(), p, 3);
            const auto items = comp.propose();
            const QString mainTitle = titleOf(items[1].recipeId);
            CHECK(mainTitle.contains("Zander") || mainTitle.contains("Lachs") || mainTitle.contains("Thunfisch"), "Fisch als Hauptgang: " + mainTitle);
            CHECK(!titleOf(items[0].recipeId).contains("Ziegenkäse"), "ausgeschlossene Zutat");
        }
        // Speichern, Laden, Export
        Menu::Prefs p;
        p.courses = 5;
        Menu::Composer comp(db.summaries(), p, 11);
        Menu::MenuData m;
        m.title = "Festtagsmenü";
        m.occasion = "Weihnachten im Familienkreis";
        m.date = QDate(2026, 12, 24);
        m.persons = 6;
        m.prefs = p;
        m.items = comp.propose();
        QList<Recipe> recipes;
        for (auto &it : m.items) {
            Recipe r;
            db.load(it.recipeId, &r);
            it.description = Menu::describe(r);
            recipes << r;
        }
        CHECK(Menu::saveMenu(db.folder(), m) && Menu::savedMenus(db.folder()).size() == 1, "Menü speichern");
        const Menu::MenuData back = Menu::savedMenus(db.folder()).value(0);
        CHECK(back.title == m.title && back.items.size() == 5 && back.items[2].recipeId == m.items[2].recipeId && back.date == m.date && back.persons == 6
                  && back.prefs.courses == 5,
              "Menü laden");
        const Recipe sc = Menu::scaled(recipes[3], 6);
        CHECK(qFuzzyCompare(sc.servings, 6.0) && (recipes[3].ingredients.isEmpty() || sc.ingredients[0].amount >= recipes[3].ingredients[0].amount),
              "Umrechnen auf 6 Personen");
        CHECK(MenuExport::dateText(m.date) == "Donnerstag, 24. Dezember 2026", "Datum: " + MenuExport::dateText(m.date));
        MenuExport::Options eo;
        const QString tex = MenuExport::toLatex(m, recipes, eo);
        CHECK(tex.contains("\\vmRahmen") && tex.contains("Festtagsmenü") && tex.contains("Zwischengang") && tex.count("\\section{") == 5, "LaTeX-Menü");
        const QString dirM = tmpM.filePath("export");
        QDir().mkpath(dirM);
        CHECK(MenuExport::writeOdt(dirM + "/menue.odt", m, recipes, eo), "Writer-Menü schreiben");
        CHECK(MenuExport::writeLatex(dirM + "/" + MenuExport::defaultFileName(m, "tex"), m, recipes, eo), "LaTeX-Menü schreiben: " + MenuExport::defaultFileName(m, "tex"));
        if (qEnvironmentVariableIsSet("VIVIA_TEX_TEST")) {
            for (auto cls : { LatexExport::DocClass::ScrBook, LatexExport::DocClass::Book }) {
                eo.docClass = cls;
                MenuExport::writeLatex(dirM + "/festtagsmenue.tex", m, recipes, eo);
                QProcess pr;
                pr.setWorkingDirectory(dirM);
                pr.start("latexmk", { "-pdf", "-interaction=nonstopmode", "-halt-on-error", "festtagsmenue.tex" });
                pr.waitForFinished(180000);
                CHECK(pr.exitCode() == 0 && QFileInfo::exists(dirM + "/festtagsmenue.pdf"), "Menü übersetzt (" + QString(cls == LatexExport::DocClass::Book ? "book" : "scrbook") + ")");
                if (qEnvironmentVariableIsSet("VIVIA_TEX_KEEP")) QFile::copy(dirM + "/festtagsmenue.pdf", QString("/tmp/menue-%1.pdf").arg(cls == LatexExport::DocClass::Book ? "book" : "scrbook"));
                QProcess::execute("latexmk", { "-C", "-cd", dirM + "/festtagsmenue.tex" });
            }
            if (qEnvironmentVariableIsSet("VIVIA_TEX_KEEP")) QFile::copy(dirM + "/menue.odt", "/tmp/menue.odt");
        }
        db.close();
    }

    // ---------------------------------------------------------------- Synchronisation
    {
        out << "\n=== Synchronisation ===\n";
        QTemporaryDir tmp;
        const QString root = tmp.path();
        auto mkRecipe = [&](const QString &db, const QString &id, const QString &title, const QString &instr) {
            Recipe r;
            r.id = id;
            r.title = title;
            r.servings = 2;
            r.instructions = instr;
            QDir().mkpath(db + QStringLiteral("/rezepte"));
            QFile f(db + QStringLiteral("/rezepte/") + id + QStringLiteral(".vmr"));
            f.open(QIODevice::WriteOnly);
            f.write(QJsonDocument(r.toJson()).toJson());
        };
        auto readRecipe = [&](const QString &db, const QString &id) {
            QFile f(db + QStringLiteral("/rezepte/") + id + QStringLiteral(".vmr"));
            if (!f.open(QIODevice::ReadOnly)) return QJsonObject();
            return QJsonDocument::fromJson(f.readAll()).object();
        };
        auto recipeCount = [&](const QString &db) { return QDir(db + QStringLiteral("/rezepte")).entryList({ QStringLiteral("*.vmr") }, QDir::Files).size(); };
        auto writeJson = [&](const QString &file, const QJsonObject &o) {
            QDir().mkpath(QFileInfo(file).absolutePath());
            QFile f(file);
            f.open(QIODevice::WriteOnly);
            f.write(QJsonDocument(o).toJson());
        };
        auto readJsonF = [&](const QString &file) {
            QFile f(file);
            f.open(QIODevice::ReadOnly);
            return QJsonDocument::fromJson(f.readAll()).object();
        };
        const QString dbA = root + "/A/db", appA = root + "/A/app", dbB = root + "/B/db", appB = root + "/B/app", store = root + "/store";
        QDir().mkpath(dbB);
        writeJson(dbA + "/viviameals.vmdb", QJsonObject{ { "format", "ViviaMeals-Database" }, { "name", "Familienküche" } });
        const QString r1 = "11111111-1111-1111-1111-111111111111", r2 = "22222222-2222-2222-2222-222222222222", r3 = "33333333-3333-3333-3333-333333333333";
        mkRecipe(dbA, r1, "Linsensuppe", "Kochen.");
        mkRecipe(dbA, r2, "Apfelkuchen", "Backen.");
        auto profile = [](const QString &date, double kg) {
            return QJsonObject{ { "format", "ViviaMeals-Profiles" },
                                { "profiles", QJsonArray{ QJsonObject{ { "id", "p1" }, { "name", "Micha" },
                                                                       { "weights", QJsonArray{ QJsonObject{ { "date", date }, { "kg", kg } } } } } } } };
        };
        writeJson(appA + "/profile.json", profile("2026-11-01", 82.0));
        writeJson(appA + "/tagebuch/p1.json", QJsonObject{ { "format", "ViviaMeals-Tagebuch" },
                                                           { "entries", QJsonArray{ QJsonObject{ { "id", "e1" }, { "when", "2026-11-01T12:00:00" }, { "title", "Mittag" } } } } });
        auto sync = [&](const QString &db, const QString &app, Sync::Transport *t = nullptr) {
            std::unique_ptr<Sync::Transport> own;
            if (!t) {
                own.reset(new Sync::LocalTransport(store));
                t = own.get();
            }
            Sync::Engine e(t, db, app);
            const Sync::Result r = e.run();
            out << "  " << QFileInfo(QFileInfo(db).absolutePath()).fileName() << ": " << r.summary() << "\n";
            return r;
        };
        Sync::Result ra = sync(dbA, appA);
        CHECK(ra.ok && ra.uploaded >= 6, "erster Abgleich lädt alles hoch: " + ra.summary());
        CHECK(Sync::Store(store).info().initialized && Sync::Store(store).info().name == "Familienküche", "Sync-Speicher angelegt");
        ra = sync(dbA, appA);
        CHECK(ra.ok && ra.uploaded == 0 && ra.downloaded == 0, "zweiter Abgleich ohne Änderung");
        Sync::Result rb = sync(dbB, appB);
        CHECK(rb.ok && rb.dbChanged && rb.appChanged && recipeCount(dbB) == 2 && QFileInfo::exists(appB + "/tagebuch/p1.json")
                  && QFileInfo::exists(dbB + "/viviameals.vmdb"),
              "neues Gerät lädt die Datenbank vollständig");
        // ändern, löschen, neu
        mkRecipe(dbB, r1, "Linsensuppe", "Kochen, dann würzen.");
        QFile::remove(dbB + "/rezepte/" + r2 + ".vmr");
        mkRecipe(dbA, r3, "Pfannkuchen", "Braten.");
        rb = sync(dbB, appB);
        ra = sync(dbA, appA);
        CHECK(ra.ok && readRecipe(dbA, r1).value("instructions").toString().contains("würzen") && !QFileInfo::exists(dbA + "/rezepte/" + r2 + ".vmr")
                  && ra.deletedLocal == 1,
              "Änderung und Löschung kommen an");
        rb = sync(dbB, appB);
        CHECK(rb.ok && QFileInfo::exists(dbB + "/rezepte/" + r3 + ".vmr"), "neues Rezept kommt an");
        // Konflikt: beide ändern dasselbe Rezept
        mkRecipe(dbA, r3, "Pfannkuchen", "Braten in Butter.");
        mkRecipe(dbB, r3, "Pfannkuchen", "Braten in Öl.");
        ra = sync(dbA, appA);
        rb = sync(dbB, appB);
        CHECK(rb.ok && rb.conflicts.size() == 1 && rb.conflicts.value(0).contains("Konflikt") && recipeCount(dbB) == 3, "Konflikt: beide Fassungen behalten");
        CHECK(readRecipe(dbB, r3).value("instructions").toString().contains("Öl"), "eigene Fassung bleibt unter dem alten Rezept");
        ra = sync(dbA, appA);
        CHECK(ra.ok && recipeCount(dbA) == 3 && readRecipe(dbA, r3).value("instructions").toString().contains("Öl"), "Konfliktkopie auf allen Geräten");
        // Zusammenführen: Gewicht auf beiden Geräten, Tagebuch
        writeJson(appA + "/profile.json", [&] { QJsonObject p = profile("2026-11-01", 82.0); QJsonArray a = p["profiles"].toArray(); QJsonObject x = a[0].toObject();
            QJsonArray w = x["weights"].toArray(); w.append(QJsonObject{ { "date", "2026-11-05" }, { "kg", 81.5 } }); x["weights"] = w; a[0] = x; p["profiles"] = a; return p; }());
        writeJson(appB + "/profile.json", [&] { QJsonObject p = profile("2026-11-01", 82.0); QJsonArray a = p["profiles"].toArray(); QJsonObject x = a[0].toObject();
            QJsonArray w = x["weights"].toArray(); w.append(QJsonObject{ { "date", "2026-11-08" }, { "kg", 81.0 } }); x["weights"] = w; a[0] = x;
            a.append(QJsonObject{ { "id", "p2" }, { "name", "Gast" } }); p["profiles"] = a; return p; }());
        ra = sync(dbA, appA);
        rb = sync(dbB, appB);
        ra = sync(dbA, appA);
        const QJsonArray profs = readJsonF(appA + "/profile.json").value("profiles").toArray();
        CHECK(rb.merged == 1 && profs.size() == 2 && profs[0].toObject().value("weights").toArray().size() == 3, "Profile/Gewichte zusammengeführt");
        CHECK(readJsonF(appA + "/profile.json") == readJsonF(appB + "/profile.json"), "Profile auf beiden Geräten gleich");
        // Sperre und veraltete Revision
        Sync::Store st(store);
        CHECK(st.lock("anderes|Laptop"), "Sperre setzen");
        ra = sync(dbA, appA);
        CHECK(!ra.ok && ra.error.contains("Laptop"), "gesperrter Speicher: " + ra.error);
        st.unlock("anderes|Laptop");
        bool conflict = false;
        int rev = 0;
        CHECK(!st.commit(st.manifest().revision - 1, QJsonObject(), &rev, &conflict) && conflict, "veraltete Revision wird abgelehnt");
        CHECK(Sync::validPath("db/rezepte/x.vmr") && !Sync::validPath("db/../x") && !Sync::validPath("/etc/passwd") && !Sync::validPath("x/y"), "Pfadprüfung");
        // LAN-Server (gleiches HTTP-Protokoll wie das PHP-Skript)
        Sync::Server server;
        server.setPersistTokens(false);
        QString err;
        const QString hostStore = root + "/hoststore";
        CHECK(server.start(hostStore, "Familienküche", 0, &err), "LAN-Server startet: " + err);
        const QString url = QStringLiteral("http://127.0.0.1:%1/").arg(server.port());
        {
            Sync::HttpTransport bad(url, "falsch");
            Sync::StoreInfo i;
            CHECK(!bad.info(&i) && bad.lastError().contains("verweigert"), "ohne Schlüssel kein Zugang: " + bad.lastError());
        }
        QString token;
        CHECK(!Sync::HttpTransport::pair(url, "000000x", &token, &err), "falscher Kopplungscode");
        CHECK(Sync::HttpTransport::pair(url, server.pairingCode(), &token, &err) && token.size() > 30, "Kopplung: " + err);
        {
            Sync::HttpTransport ht(url, token);
            ra = sync(dbA, appA, &ht);
            CHECK(ra.ok && ra.uploaded >= 6, "Hochladen über HTTP: " + ra.summary());
        }
        const QString dbC = root + "/C/db", appC = root + "/C/app";
        QDir().mkpath(dbC);
        Sync::Connection c;
        c.kind = Sync::Connection::Kind::Lan;
        c.url = url;
        c.token = token;
        QString invName;
        const Sync::Connection back = Sync::Connection::fromInvitation(c.invitation("Familienküche"), &invName);
        CHECK(back.url == url && back.token == token && invName == "Familienküche" && back.kind == Sync::Connection::Kind::Lan, "Einladungscode");
        CHECK(c.save(dbC) && Sync::Connection::load(dbC).token == token, "Verbindung speichern");
        {
            std::unique_ptr<Sync::Transport> t(Sync::makeTransport(Sync::Connection::load(dbC), dbC));
            Sync::Result rc = sync(dbC, appC, t.get());
            CHECK(rc.ok && recipeCount(dbC) == 3 && readJsonF(appC + "/profile.json") == readJsonF(appA + "/profile.json"), "Laden über HTTP: " + rc.summary());
            mkRecipe(dbC, r1, "Linsensuppe", "Kochen über das Netz.");
            rc = sync(dbC, appC, t.get());
            Sync::HttpTransport ht(url, token);
            ra = sync(dbA, appA, &ht);
            CHECK(ra.ok && readRecipe(dbA, r1).value("instructions").toString().contains("Netz"), "Änderung über HTTP");
        }
        const QList<Sync::Found> found = Sync::discover(600);
        bool seen = false;
        for (const auto &f : found) seen |= f.name == "Familienküche";
        CHECK(seen, "Freigabe im lokalen Netz gefunden");
        server.stop();
        // PHP-Skript
        const QString php = Sync::phpScript(Sync::sha256("geheim"));
        CHECK(php.contains(Sync::sha256("geheim")) && !php.contains("@TOKEN@") && !php.contains("@HTACCESS@") && php.contains("hash_equals")
                  && php.contains("Require all denied"),
              "PHP-Skript");
        const QString phpBin = QStandardPaths::findExecutable("php");
        if (!phpBin.isEmpty()) {
            QFile f(root + "/s.php");
            f.open(QIODevice::WriteOnly);
            f.write(php.toUtf8());
            f.close();
            QProcess p;
            p.start(phpBin, { "-l", f.fileName() });
            p.waitForFinished();
            CHECK(p.exitCode() == 0, "php -l: " + QString::fromUtf8(p.readAllStandardOutput()));
            // echtes PHP: eingebauter Webserver mit dem erzeugten Skript
            QDir().mkpath(root + "/web");
            QFile w(root + "/web/viviameals-sync.php");
            w.open(QIODevice::WriteOnly);
            w.write(php.toUtf8());
            w.close();
            QTcpServer probe;
            probe.listen(QHostAddress::LocalHost, 0);
            const quint16 phpPort = probe.serverPort();
            probe.close();
            QProcess web;
            web.start(phpBin, { "-S", QStringLiteral("127.0.0.1:%1").arg(phpPort), "-t", root + "/web" });
            web.waitForStarted();
            QThread::msleep(700);
            const QString purl = QStringLiteral("http://127.0.0.1:%1/viviameals-sync.php").arg(phpPort);
            {
                Sync::HttpTransport bad(purl, "falsch");
                Sync::StoreInfo i;
                CHECK(!bad.info(&i), "PHP: falscher Schlüssel abgelehnt");
                Sync::HttpTransport ht(purl, "geheim");
                ra = sync(dbA, appA, &ht);
                CHECK(ra.ok && ra.uploaded >= 6, "PHP: Hochladen: " + ra.summary());
                CHECK(QFileInfo::exists(root + "/web/vm-sync-daten/.htaccess"), "PHP: Datenordner gesperrt");
                const QString dbD = root + "/D/db", appD = root + "/D/app";
                QDir().mkpath(dbD);
                Sync::HttpTransport hd(purl, "geheim");
                Sync::Result rd = sync(dbD, appD, &hd);
                CHECK(rd.ok && recipeCount(dbD) == 3 && readJsonF(appD + "/profile.json") == readJsonF(appA + "/profile.json"), "PHP: Laden: " + rd.summary());
                mkRecipe(dbD, r2, "Apfelkuchen", "Neu gebacken.");
                QFile::remove(dbD + "/rezepte/" + r3 + ".vmr");
                rd = sync(dbD, appD, &hd);
                ra = sync(dbA, appA, &ht);
                CHECK(ra.ok && recipeCount(dbA) == 3 && QFileInfo::exists(dbA + "/rezepte/" + r2 + ".vmr") && !QFileInfo::exists(dbA + "/rezepte/" + r3 + ".vmr"),
                      "PHP: neu und gelöscht kommen an");
                Sync::Store(root + "/web/vm-sync-daten").lock("anderes|Tablet");
                ra = sync(dbA, appA, &ht);
                CHECK(!ra.ok && ra.error.contains("Tablet"), "PHP: Sperre: " + ra.error);
                // viele neue Rezepte auf einmal: Zwischenstände (alle 150 Dateien) werden eingetragen
                QFile::remove(root + "/web/vm-sync-daten/lock.json");
                const int revBefore = Sync::Store(root + "/web/vm-sync-daten").manifest().revision;
                for (int k = 0; k < 400; ++k)
                    mkRecipe(dbA, QUuid::createUuid().toString(QUuid::WithoutBraces), QStringLiteral("Massenrezept %1").arg(k), "Viele auf einmal.");
                ra = sync(dbA, appA, &ht);
                const int revAfter = Sync::Store(root + "/web/vm-sync-daten").manifest().revision;
                CHECK(ra.ok && ra.uploaded >= 400 && revAfter - revBefore >= 3, QStringLiteral("PHP: 400 Rezepte mit Zwischenständen (Revision %1 → %2): ").arg(revBefore).arg(revAfter) + ra.summary());
                rd = sync(dbD, appD, &hd);
                CHECK(rd.ok && recipeCount(dbD) == recipeCount(dbA), QStringLiteral("PHP: 400 Rezepte geladen (%1/%2)").arg(recipeCount(dbD)).arg(recipeCount(dbA)));
            }
            web.kill();
            web.waitForFinished();
        }
        CHECK(Sync::newToken().size() == 43, "Zugangsschlüssel");
    }



    out << "\n=== Ambrosia ===\n";
    {
        const QString rtf = QStringLiteral(
            "{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0\\fnil\\fcharset0 Arial;}{\\f1\\fnil\\fcharset2 Symbol;}}\n"
            "\\viewkind4\\uc1\\pard\\lang2055\\fs20 \\b Vorbereitung\\b0\n\\par \\pard{\\pntext\\f1\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf1\\pnindent0{\\pntxtb\\'B7}}"
            "\\fi-255\\li255 Gl\\'e4ser vorw\\'e4rmen\n\\par {\\pntext\\f1\\'B7\\tab}Butter \\i weich\\i0  r\\'fchren, 5 * 3 \\{x\\}\n\\par \\pard \n\\par Schlu\\'df mit \\u8364? Euro\n\\par }\n");
        const QString m = Ambrosia::rtfToMarkup(rtf);
        CHECK(m == QStringLiteral("**Vorbereitung**\n\n- Gläser vorwärmen\n- Butter *weich* rühren, 5 * 3 {x}\n\nSchluß mit € Euro"), "RTF → Auszeichnung: " + m);
        CHECK(Ambrosia::rtfToPlain(QStringLiteral("kein RTF")) == QStringLiteral("kein RTF"), "Text ohne RTF bleibt");
        // Bild als Windows-1252-Zeichen in UTF-16 (so legt Ambrosia JPEGs ab)
        const QByteArray jpeg("\xFF\xD8\xFF\xE0\x00\x10JFIF\x80\x9F\xA0\xFF\xD9", 15);
        QByteArray wide;
        for (char ch : jpeg) {
            const QString u = QString::fromLatin1(&ch, 1);
            QChar q = u.at(0);
            const quint8 b = quint8(ch);
            if (b == 0x80) q = QChar(0x20AC);
            if (b == 0x9F) q = QChar(0x0178);
            wide += char(q.unicode() & 0xFF);
            wide += char(q.unicode() >> 8);
        }
        CHECK(Ambrosia::imageFromBlob(wide) == jpeg, "Foto aus aufgeweitetem Blob");
        CHECK(Ambrosia::imageFromBlob(QByteArray("OLEhead") + jpeg) == jpeg, "Foto nach OLE-Kopf");
        QString note;
        CHECK(Ambrosia::unitName(31, 1, &note) == "g" && Ambrosia::unitName(17, 1, &note) == "EL" && Ambrosia::unitName(34, 0, &note).isEmpty()
                  && note == "nach Belieben" && !Ambrosia::knownUnit(99),
              "Einheiten");
        Jet::Database db;
        QString err;
        CHECK(!db.openData(QByteArray(8192, 'x'), &err) && err.contains("Access"), "keine Access-Datei: " + err);
        // echte Ambrosia-Datenbank (nicht im Quellbaum, persönliche Daten): VIVIA_AMBROSIA_TEST=<datei.mdb>
        const QString sample = qEnvironmentVariable("VIVIA_AMBROSIA_TEST");
        if (!sample.isEmpty() && QFileInfo::exists(sample)) {
            CHECK(Ambrosia::isAmbrosia(sample), "Ambrosia erkannt");
            const auto res = Importers::importFile(sample, Importers::Format::Unknown);
            int photos = 0, steps = 0, headings = 0;
            for (const Recipe &r : res.recipes) {
                if (!r.image.isEmpty()) ++photos;
                if (Markup::hasMarkup(r.instructions)) ++steps;
                for (const Ingredient &i : r.ingredients) headings += i.heading;
            }
            CHECK(res.recipes.size() == 9 && photos == 8 && steps >= 8 && headings >= 6, QStringLiteral("Beispieldatenbank: %1 Rezepte, %2 Fotos").arg(res.recipes.size()).arg(photos));
            for (const Recipe &r : res.recipes)
                if (r.title == QStringLiteral("Bärlauchsuppe"))
                    CHECK(r.servings == 4 && r.prepMinutes == 35 && r.source == QStringLiteral("Saisonküche 03/2007, S. 19") && r.hasTag("suppen")
                              && r.ingredients.value(5).unit == "EL" && r.ingredients.value(5).name == "Butter",
                          "Bärlauchsuppe: Portionen, Zeit, Quelle, Kategorie, Zutat");
        }
    }



    out << "\n=== Strichcode ===\n";
    {
        // EAN-13 selbst zeichnen (Muster wie auf der Verpackung), dann lesen
        const QStringList eanL{ "0001101", "0011001", "0010011", "0111101", "0100011", "0110001", "0101111", "0111011", "0110111", "0001011" };
        const QStringList eanG{ "0100111", "0110011", "0011011", "0100001", "0011101", "0111001", "0000101", "0010001", "0001001", "0010111" };
        const QStringList eanR{ "1110010", "1100110", "1101100", "1000010", "1011100", "1001110", "1010000", "1000100", "1001000", "1110100" };
        const QStringList eanP{ "LLLLLL", "LLGLGG", "LLGGLG", "LLGGGL", "LGLLGG", "LGGLLG", "LGGGLL", "LGLGLG", "LGLGGL", "LGGLGL" };
        auto bits13 = [&](const QString &c) {
            QString b = QStringLiteral("101");
            for (int i = 0; i < 6; ++i) {
                const int d = c.at(i + 1).digitValue();
                b += eanP.at(c.at(0).digitValue()).at(i) == QLatin1Char('L') ? eanL.at(d) : eanG.at(d);
            }
            b += QStringLiteral("01010");
            for (int i = 7; i < 13; ++i) b += eanR.at(c.at(i).digitValue());
            return b + QStringLiteral("101");
        };
        auto draw = [](const QString &bits, int mod, int angle) {
            QImage img((int(bits.size()) + 24) * mod + 200, 400, QImage::Format_RGB32);
            img.fill(QColor(200, 170, 140));
            QPainter p(&img);
            p.fillRect(QRect(100 - 12 * mod / 2, 80, (int(bits.size()) + 24) * mod, 240), Qt::white);
            for (int i = 0; i < bits.size(); ++i)
                if (bits[i] == '1') p.fillRect(QRect(100 + 6 * mod + i * mod, 100, mod, 200), QColor(25, 25, 25));
            p.end();
            return angle ? img.transformed(QTransform().rotate(angle)) : img;
        };
        CHECK(Barcode::checksumOk("4006381333931") && !Barcode::checksumOk("4006381333932") && Barcode::checksumOk("96385074"), "Prüfziffer");
        const QStringList codes{ "4006381333931", "3017620422003", "0012345678905" };
        QStringList bad;
        for (const QString &c : codes)
            for (int angle : { 0, 90, 180, 12 }) {
                const Barcode::Result r = Barcode::decode(draw(bits13(c), 3, angle));
                if (r.code != c) bad << QStringLiteral("%1/%2°→%3").arg(c).arg(angle).arg(r.code);
            }
        CHECK(bad.isEmpty(), "EAN-13 gelesen: " + bad.join(", "));
        QImage noise(800, 600, QImage::Format_RGB32);
        for (int y = 0; y < noise.height(); ++y)
            for (int x = 0; x < noise.width(); ++x) {
                const int v = ((x * 7 + y * 13) ^ (x * y)) & 255;
                noise.setPixel(x, y, qRgb(v, v, v));
            }
        CHECK(!Barcode::decode(noise).ok(), "kein Code im Rauschen");
        // Kameraauswahl: gleichnamige nummerieren, Vorrang laufend > gespeichert > Name > Standard > erste
        const QStringList cams{ QStringLiteral("Integrated Camera"), QStringLiteral("USB Camera"), QStringLiteral("USB Camera") };
        const QStringList lab = Barcode::uniqueLabels(cams);
        CHECK(lab == QStringList({ "Integrated Camera", "USB Camera", "USB Camera (2)" }), "Kameranamen nummeriert: " + lab.join('|'));
        const QList<QByteArray> ids{ "int0", "usbA", "usbB" };
        CHECK(Barcode::pickCamera({}, {}, {}, {}, {}, {}) == -1, "keine Kamera");
        CHECK(Barcode::pickCamera(ids, cams, "usbB", "usbA", {}, "int0") == 2, "laufende Kamera bleibt");
        CHECK(Barcode::pickCamera(ids, cams, {}, "usbA", {}, "int0") == 1, "gespeicherte Kennung");
        CHECK(Barcode::pickCamera(ids, cams, {}, "weg", {}, "usbB") == 2, "getrennt -> Systemstandard");
        CHECK(Barcode::pickCamera(ids, cams, {}, {}, QStringLiteral("Integrated Camera"), "usbA") == 0, "alter Name eindeutig");
        CHECK(Barcode::pickCamera(ids, cams, {}, {}, QStringLiteral("USB Camera"), "int0") == 0, "alter Name mehrdeutig -> Standard");
        CHECK(Barcode::pickCamera(ids, cams, {}, {}, {}, {}) == 0, "sonst erste");
    }

    out << "\n=== Website: Impressum und Datenschutz 0.9.15 ===\n";
    {
        WebsiteExport::Options o;
        o.legal.name = QStringLiteral("Erika Mustermann");
        o.legal.street = QStringLiteral("Musterstraße 1");
        o.legal.zipCity = QStringLiteral("12345 Musterstadt");
        o.legal.email = QStringLiteral("kontakt@beispiel.de");
        CHECK(o.legal.missing().isEmpty(), "Pflichtangaben vollständig");
        // verschleierte Adresse muss echte Zahlen-Zeichenreferenzen enthalten und vom Browser zurückübersetzbar sein
        CHECK(WebsiteExport::obfuscatedMail("a@b.de") == "&#97;&#64;&#98;&#46;&#100;&#101;", "E-Mail verschleiert: " + WebsiteExport::obfuscatedMail("a@b.de"));
        CHECK(WebRecipe::decodeEntities(WebsiteExport::obfuscatedMail("mbergmann-sh@gmx.de")) == "mbergmann-sh@gmx.de", "E-Mail zurückübersetzbar");
        WebsiteExport::Legal leer;
        CHECK(leer.missing().size() == 4, "fehlende Pflichtangaben: " + leer.missing().join(", "));
        const QString imp = WebsiteExport::impressumBody(o);
        CHECK(imp.contains(QString::fromUtf8("§ 5 DDG")) && imp.contains(QString::fromUtf8("Musterstraße 1")) && imp.contains(QString::fromUtf8("§ 18 Abs. 2 MStV"))
                  && !imp.contains("Telefon") && !imp.contains("kontakt@beispiel.de") && imp.contains(WebsiteExport::obfuscatedMail("kontakt@beispiel.de")),
              "Impressum: Angaben, kein leeres Telefon, E-Mail verschleiert");
        // ohne eigenen Verantwortlichen: Betreiber mit Anschrift
        CHECK(imp.count("Erika Mustermann") == 2, "Verantwortlicher = Betreiber");
        o.legal.phone = QStringLiteral("0123 456789");
        o.legal.responsible = QStringLiteral("Max Muster, Redaktionsweg 3, 12345 Musterstadt");
        const QString imp2 = WebsiteExport::impressumBody(o);
        CHECK(imp2.contains("Telefon: 0123 456789") && imp2.contains("Max Muster, Redaktionsweg 3"), "Telefon und eigener Verantwortlicher");
        const QString ds = WebsiteExport::datenschutzBody(o);
        CHECK(ds.contains("keine Cookies") && ds.contains("Art. 6 Abs. 1 lit. f DSGVO") && ds.contains("Art. 77 DSGVO") && ds.contains("bei einem Webhosting-Anbieter betrieben.")
                  && ds.contains("Erika Mustermann"), "Datenschutz: Kernaussagen, Hoster allgemein");
        o.legal.hoster = QStringLiteral("Beispiel-Hosting GmbH & Co. KG");
        CHECK(WebsiteExport::datenschutzBody(o).contains("bei folgendem Anbieter betrieben: Beispiel-Hosting GmbH &amp; Co. KG."), "Hoster genannt und maskiert");
        o.legal.name = QStringLiteral("<script>x</script>");
        CHECK(!WebsiteExport::impressumBody(o).contains("<script>"), "Eingaben werden maskiert");
    }

    out << "\n=== Website: Sitemap und Suchmaschinen 1.1.2 ===\n";
    {
        using WebsiteExport::normalizedSiteUrl;
        CHECK(normalizedSiteUrl("rezepte.beispiel.de") == "https://rezepte.beispiel.de/", "ohne Schema: " + normalizedSiteUrl("rezepte.beispiel.de"));
        CHECK(normalizedSiteUrl("https://www.Beispiel.de/rezepte/index.html") == "https://www.beispiel.de/rezepte/", "index.html entfernt, Host klein");
        CHECK(normalizedSiteUrl("http://beispiel.de/rezepte?x=1#a") == "http://beispiel.de/rezepte/", "Abfrage/Anker entfernt, Schrägstrich");
        CHECK(normalizedSiteUrl("localhost").isEmpty() && normalizedSiteUrl("ftp://x.de/").isEmpty() && normalizedSiteUrl("").isEmpty(), "ungültige Adressen");

        Recipe r;
        r.title = QStringLiteral("Apfelkuchen </script> vom Blech");
        r.servings = 12;
        r.prepMinutes = 60;
        for (const char *l : { "1 kg Äpfel", "250 g Mehl", "200 g Butter", "3 Eier" }) r.ingredients << IngredientParser::parseLine(QString::fromUtf8(l));
        r.instructions = QStringLiteral("Teig **kneten**.\n\n1. Äpfel schälen\n2. Backen");
        r.tags << "backen" << "vegetarisch";
        r.created = QDateTime(QDate(2026, 3, 1), QTime(12, 0));
        r.modified = QDateTime(QDate(2026, 11, 20), QTime(12, 0));
        Nutrition::analyze(r);
        const QString desc = WebsiteExport::recipeDescription(r);
        CHECK(desc.startsWith(QString::fromUtf8("Rezept für Apfelkuchen")) && desc.contains("12 Portionen") && desc.contains("60 Minuten")
                  && desc.contains("kcal") && desc.contains(QString::fromUtf8("Äpfel")) && desc.size() <= 157, "Beschreibung: " + desc);
        WebsiteExport::Options o;
        o.author = QStringLiteral("Micha B.");
        const QString js = WebsiteExport::recipeJsonLd(r, o, "https://x.de/bilder/a.jpg", "https://x.de/rezepte/a.html");
        const QJsonObject jo = QJsonDocument::fromJson(js.toUtf8()).object();
        CHECK(!js.contains("</") && jo.value("@type").toString() == "Recipe" && jo.value("name").toString().contains("</script>"), "JSON-LD gültig, </ maskiert");
        CHECK(jo.value("recipeIngredient").toArray().size() == 4 && jo.value("recipeInstructions").toArray().size() == 3
                  && jo.value("recipeInstructions").toArray().at(0).toObject().value("text").toString() == QString::fromUtf8("Teig kneten."),
              "Zutaten und Schritte ohne Auszeichnung");
        CHECK(jo.value("totalTime").toString() == "PT60M" && jo.value("recipeYield").toString() == "12 Portionen" && jo.value("datePublished").toString() == "2026-03-01"
                  && jo.value("dateModified").toString() == "2026-11-20" && jo.value("author").toObject().value("name").toString() == "Micha B.",
              "Zeit, Menge, Datum, Autor");
        CHECK(jo.value("nutrition").toObject().value("calories").toString().endsWith(" kcal") && jo.value("suitableForDiet").toArray().size() == 1
                  && jo.value("image").toArray().at(0).toString() == "https://x.de/bilder/a.jpg" && jo.value("keywords").toString().contains("Backen"),
              "Nährwerte, vegetarisch, Bild, Stichwörter");
        const QString sm = WebsiteExport::sitemapXml("https://x.de/", { { "", QDate(2026, 11, 20) }, { "rezepte/a&b.html", {} } });
        CHECK(sm.contains("<loc>https://x.de/</loc><lastmod>2026-11-20</lastmod>") && sm.contains("<loc>https://x.de/rezepte/a&amp;b.html</loc></url>")
                  && sm.contains("sitemaps.org/schemas/sitemap/0.9"), "Sitemap");
        CHECK(WebsiteExport::robotsTxt("https://x.de/rezepte/").contains("Disallow: /rezepte/suche.php") && WebsiteExport::robotsTxt("https://x.de/rezepte/").contains("Sitemap: https://x.de/rezepte/sitemap.xml")
                  && !WebsiteExport::robotsTxt(QString()).contains("Sitemap"), "robots.txt");

        // ganze Website mit und ohne Adresse
        QTemporaryDir site;
        RecipeDb &sdb = RecipeDb::instance();
        CHECK(sdb.create(site.filePath("db"), "SEO"), "SEO-Datenbank");
        r.id.clear();
        sdb.save(r);
        Recipe r2 = r;
        r2.id.clear();
        r2.title = QStringLiteral("Zweites Rezept");
        sdb.save(r2);
        o.siteUrl = QStringLiteral("rezepte.beispiel.de");
        o.legal.name = "A"; o.legal.street = "B"; o.legal.zipCity = "C"; o.legal.email = "a@b.de";
        QString err;
        CHECK(WebsiteExport::exportSite(site.filePath("web"), o, &err), "Website mit Adresse " + err);
        auto rd = [&](const QString &f) { QFile x(site.filePath("web/" + f)); return x.open(QIODevice::ReadOnly) ? QString::fromUtf8(x.readAll()) : QString(); };
        const QString smx = rd("sitemap.xml");
        const QStringList pages = QDir(site.filePath("web/rezepte")).entryList({ "*.html" }, QDir::Files);
        CHECK(pages.size() == 2 && smx.count("<url>") == 2 + 2 + 2 && smx.contains("https://rezepte.beispiel.de/rezepte/" + pages.first())
                  && smx.contains("<lastmod>" + QDate::currentDate().toString(Qt::ISODate) + "</lastmod>") && !smx.contains("suche.php") && !smx.contains("impressum"),
              QStringLiteral("Sitemap: Start, Themenübersicht, 2 Themen, 2 Rezepte (%1 Einträge)").arg(smx.count("<url>")));
        const QString page = rd("rezepte/" + pages.first());
        CHECK(page.contains("<meta name=\"description\" content=\"Rezept f") && page.contains("<link rel=\"canonical\" href=\"https://rezepte.beispiel.de/rezepte/")
                  && page.contains("application/ld+json") && page.contains("og:type\" content=\"article\"") && page.contains("rel=\"icon\""),
              "Rezeptseite: Beschreibung, Canonical, JSON-LD, Open Graph");
        CHECK(rd("index.html").contains("\"@type\":\"WebSite\"") && rd("index.html").contains("<link rel=\"canonical\" href=\"https://rezepte.beispiel.de/\">"), "Startseite: WebSite, Canonical");
        CHECK(rd("robots.txt").contains("Sitemap: https://rezepte.beispiel.de/sitemap.xml") && rd("suche.php").contains("noindex"), "robots.txt, Suche noindex");
        o.siteUrl.clear();
        CHECK(WebsiteExport::exportSite(site.filePath("web"), o, &err), "Website ohne Adresse " + err);
        CHECK(!QFile::exists(site.filePath("web/sitemap.xml")) && !rd("rezepte/" + pages.first()).contains("canonical")
                  && rd("rezepte/" + pages.first()).contains("application/ld+json") && !rd("robots.txt").contains("Sitemap"),
              "ohne Adresse: keine Sitemap, kein Canonical, JSON-LD bleibt");
        sdb.close();
    }

    out << "\n=== Website: Spendenhinweis (PayPal) 1.1.1 ===\n";
    {
        using WebsiteExport::normalizedPayPalUrl;
        const QString me = QStringLiteral("https://www.paypal.me/michaelbergmann1570");
        CHECK(normalizedPayPalUrl(me) == me, "Adresse bleibt");
        CHECK(normalizedPayPalUrl("paypal.me/michaelbergmann1570") == me, "ohne https und www");
        CHECK(normalizedPayPalUrl("  http://PayPal.me/michaelbergmann1570 ") == me, "http, Großschreibung, Leerzeichen");
        CHECK(normalizedPayPalUrl("https://www.paypal.me/michaelbergmann1570/5EUR") == me + "/5EUR", "mit Betrag");
        CHECK(normalizedPayPalUrl("https://www.paypal.com/donate/?hosted_button_id=ABC").startsWith("https://www.paypal.com/donate"), "paypal.com-Spendenlink");
        CHECK(normalizedPayPalUrl("https://paypal.me/").isEmpty() && normalizedPayPalUrl("").isEmpty(), "ohne Namen ungültig");
        CHECK(normalizedPayPalUrl("https://paypal.me.evil.example/x").isEmpty() && normalizedPayPalUrl("https://evilpaypal.com/x").isEmpty()
                  && normalizedPayPalUrl("javascript:alert(1)").isEmpty(), "fremde Adressen abgelehnt");

        WebsiteExport::Options o;
        o.legal.name = QStringLiteral("Erika Mustermann");
        o.legal.street = QStringLiteral("Musterstraße 1");
        o.legal.zipCity = QStringLiteral("12345 Musterstadt");
        o.legal.email = QStringLiteral("kontakt@beispiel.de");
        CHECK(WebsiteExport::donationHtml(o).isEmpty(), "aus: kein Block");
        o.donation.enabled = true;
        CHECK(WebsiteExport::donationHtml(o).isEmpty(), "ohne Adresse: kein Block");
        CHECK(!WebsiteExport::datenschutzBody(o).contains("PayPal") && WebsiteExport::datenschutzBody(o).contains("<h2>7. Ihre Rechte</h2>"),
              "Datenschutz ohne PayPal-Abschnitt");
        o.donation.url = QStringLiteral("paypal.me/michaelbergmann1570");
        const QString d = WebsiteExport::donationHtml(o);
        CHECK(d.startsWith("<hr class=\"donate-rule\">") && d.contains(QString::fromUtf8("kleinen Obolus für meine Gewürzekasse - besten Dank!"))
                  && d.contains("href=\"" + me + "\"") && d.contains("rel=\"noopener noreferrer\"") && !d.contains("<script") && !d.contains("<img"),
              "Linie, Vorgabetext, Link, nichts eingebunden");
        CHECK(d.indexOf("<hr") < d.indexOf("Obolus") && d.indexOf("Obolus") < d.indexOf("class=\"paypal\""), "Reihenfolge Linie – Text – Schaltfläche");
        const QString ds = WebsiteExport::datenschutzBody(o);
        CHECK(ds.contains("<h2>7. Spenden über PayPal</h2>") && ds.contains("<h2>8. Ihre Rechte</h2>") && ds.contains("Art. 6 Abs. 1 lit. b DSGVO"),
              "Datenschutz mit PayPal-Abschnitt, Nummern verschoben");
        o.donation.text = QStringLiteral("Danke <b>sehr</b>");
        CHECK(WebsiteExport::donationHtml(o).contains("Danke &lt;b&gt;sehr&lt;/b&gt;"), "eigener Text maskiert");
        o.donation.text.clear();

        // ganze Website: Block auf jeder Rezeptseite, nicht auf Start- und Themenseiten
        QTemporaryDir site;
        QString err;
        RecipeDb &sdb = RecipeDb::instance();
        CHECK(sdb.create(site.filePath("db"), "Spende"), "Spenden-Datenbank");
        for (int i = 0; i < 3; ++i) {
            Recipe r;
            r.title = QStringLiteral("Spendenrezept %1").arg(i);
            r.servings = 2;
            r.ingredients << IngredientParser::parseLine(QStringLiteral("200 g Mehl"));
            r.instructions = QStringLiteral("Verrühren.");
            r.tags << QStringLiteral("backen");
            Nutrition::analyze(r);
            sdb.save(r);
        }
        CHECK(WebsiteExport::exportSite(site.filePath("web"), o, &err), "Website exportiert " + err);
        sdb.close();
        const QStringList pages = QDir(site.filePath("web/rezepte")).entryList({ "*.html" }, QDir::Files);
        int with = 0;
        for (const QString &f : pages) {
            QFile pf(site.filePath("web/rezepte/" + f));
            if (!pf.open(QIODevice::ReadOnly)) continue;
            const QString html = QString::fromUtf8(pf.readAll());
            const int hr = html.indexOf("<hr class=\"donate-rule\">");
            if (hr > html.indexOf("<h2>Zubereitung</h2>") && hr < html.indexOf(QString::fromUtf8("<h2>Nährwerte</h2>")) && html.indexOf(QString::fromUtf8("<h2>Nährwerte</h2>")) > 0
                && html.count("class=\"paypal\"") == 1) ++with;
        }
        CHECK(!pages.isEmpty() && with == pages.size(), QStringLiteral("Spendenblock auf %1 von %2 Rezeptseiten").arg(with).arg(pages.size()));
        QFile idx(site.filePath("web/index.html"));
        CHECK(idx.open(QIODevice::ReadOnly) && !QString::fromUtf8(idx.readAll()).contains("donate"), "Startseite ohne Spendenblock");
        QFile ds2(site.filePath("web/datenschutz.html"));
        CHECK(ds2.open(QIODevice::ReadOnly) && QString::fromUtf8(ds2.readAll()).contains("Spenden über PayPal"), "datenschutz.html mit PayPal-Abschnitt");
        QFile css(site.filePath("web/assets/style.css"));
        CHECK(css.open(QIODevice::ReadOnly) && QString::fromUtf8(css.readAll()).contains("a.paypal"), "CSS für die Schaltfläche");
    }

    out << "\n=== Küchen-Glossar 0.9.12 ===\n";
    {
        const auto &all = KitchenGlossary::entries();
        CHECK(all.size() > 300 && KitchenGlossary::categories().size() >= 13, "Glossar geladen: " + QString::number(all.size()));
        QStringList broken;
        for (const auto &e : all) {
            if (e.text.isEmpty() || e.category.isEmpty()) broken << e.term;
            for (const QString &ref : e.seeAlso)
                if (KitchenGlossary::indexOf(ref) < 0) broken << e.term + " → " + ref;
        }
        CHECK(broken.isEmpty(), "Glossar vollständig, Verweise gültig: " + broken.join(", "));
        auto first = [&](const QString &q, const QString &cat = QString()) {
            const QList<int> r = KitchenGlossary::search(q, cat);
            return r.isEmpty() ? QString() : all.at(r.first()).term;
        };
        CHECK(first("bechamel") == QString::fromUtf8("Sauce béchamel"), "Suche ohne Akzente: " + first("bechamel"));
        CHECK(first("Mehlschwitze") == "Roux", "Suche in anderen Schreibweisen: " + first("Mehlschwitze"));
        CHECK(first("brunoise") == "Brunoise" && first("BRUN") == "Brunoise", "Begriff vor Erklärung: " + first("BRUN"));
        CHECK(first("oeuf poche") == QString::fromUtf8("Œuf poché"), "œ und Akzente: " + first("oeuf poche"));
        CHECK(KitchenGlossary::search("weiße butter").contains(KitchenGlossary::indexOf("Beurre blanc")), "mehrere Wörter");
        CHECK(KitchenGlossary::search(QString(), QString::fromUtf8("Küchenbrigade & Organisation")).size() >= 10, "Kategorie-Filter");
        CHECK(KitchenGlossary::indexOf("Nussbutter") == KitchenGlossary::indexOf("Beurre noisette"), "Schreibweise führt zum Begriff");
        CHECK(KitchenGlossary::search("xyzquatsch").isEmpty(), "kein Treffer");
    }

    out << "\n=== Obst und Südfrüchte 0.9.12 ===\n";
    {
        FoodTable &ft = FoodTable::instance();
        static const QStringList keys{ "quitte", "nashi", "mispel", "pfirsich", "nektarine", "sauerkirschen", "mirabellen", "schlehen", "himbeeren", "heidelbeeren", "brombeeren", "johannisbeeren", "johannisbeeren_schwarz", "stachelbeeren", "preiselbeeren", "holunderbeeren", "sanddorn", "aronia", "hagebutten", "physalis", "goji", "mandarine", "grapefruit", "limette", "kumquat", "zitrusfrucht_sonst", "papaya", "maracuja", "kaki", "granatapfel", "feige", "datteln", "litschi", "guave", "cherimoya", "sternfrucht", "pitahaya", "kiwano", "tamarillo", "kaktusfeige", "mangostane", "durian", "jackfruit_jung", "kochbanane", "kokosnuss_frisch", "kokoswasser", "acerola", "wassermelone", "honigmelone", "apfel", "birne", "orange", "zitrone", "beeren", "kirschen", "aprikose", "mango", "melone", "trockenobst", "erdbeere", "banane", "ananas", "kiwi", "trauben" };
        QStringList clash;
        for (const QString &k : keys) {
            const Food *f = ft.find(k);
            if (!f) {
                clash << QStringLiteral("fehlt: ") + k;
                continue;
            }
            for (const QString &a : f->aliases) {
                const Food *m = ft.match(a);
                if (!m || m->key != f->key) clash << QStringLiteral("%1(%2→%3)").arg(a, f->key, m ? m->key : QStringLiteral("–"));
            }
        }
        CHECK(clash.isEmpty(), "Obstnamen eindeutig: " + clash.join(", "));
        const QList<QPair<const char *, const char *>> expect{
            { "Himbeeren", "himbeeren" }, { "TK-Himbeeren", "himbeeren" }, { "Blaubeeren", "heidelbeeren" }, { "rote Johannisbeeren", "johannisbeeren" },
            { "Cassis", "likoer" }, { "Jostabeeren", "johannisbeeren_schwarz" }, { "Pfirsiche", "pfirsich" }, { "Nektarinen", "nektarine" }, { "Schattenmorellen", "sauerkirschen" },
            { "Mandarinen", "mandarine" }, { "Clementinen", "mandarine" }, { "Limetten", "limette" }, { "Grapefruit", "grapefruit" },
            { "Granatapfelkerne", "granatapfel" }, { "Feigen", "feige" }, { "getrocknete Feigen", "trockenobst" }, { "Feigen, getrocknet", "trockenobst" },
            { "getrocknete Aprikosen", "trockenobst" }, { "Datteln", "datteln" }, { "Medjool-Datteln", "datteln" }, { "Litschis", "litschi" },
            { "Wassermelone", "wassermelone" }, { "Honigmelone", "honigmelone" }, { "Papaya", "papaya" }, { "Maracuja", "maracuja" },
            { "Sternfrucht", "sternfrucht" }, { "Drachenfrucht", "pitahaya" }, { "Kochbananen", "kochbanane" }, { "Kaki", "kaki" },
            { "Physalis", "physalis" }, { "Quitten", "quitte" }, { "Holunderbeeren", "holunderbeeren" }, { "Cranberries", "preiselbeeren" },
            { "getrocknete Cranberries", "trockenobst" }, { "junge Jackfruit", "jackfruit_jung" }, { "frische Kokosnuss", "kokosnuss_frisch" },
            { "Kokosraspel", "kokosraspel" }, { "Äpfel", "apfel" }, { "Birnen", "birne" }, { "Orangen", "orange" }, { "Zitronen", "zitrone" },
            { "Erdbeeren", "erdbeere" }, { "Mango", "mango" }, { "Aprikosen", "aprikose" }, { "Kirschen", "kirschen" }, { "Mirabellen", "mirabellen" },
            { "beef", "rindfleisch" }, { "pork", "schweinefleisch" }, { "lamb", "lamm" }, { "ground beef", "hack_rind" },
        };
        QStringList wrong;
        for (const auto &e : expect) {
            const Food *f = ft.match(QString::fromUtf8(e.first));
            if (!f || f->key != QLatin1String(e.second)) wrong << QStringLiteral("%1→%2").arg(QString::fromUtf8(e.first), f ? f->key : QStringLiteral("–"));
        }
        CHECK(wrong.isEmpty(), "Obstnamen: " + wrong.join(", "));
        auto months = [](const char *name) {
            Ingredient i;
            i.name = QString::fromUtf8(name);
            return Season::monthsFor(i);
        };
        CHECK((months("Himbeeren") & (1u << 6)) && !(months("Himbeeren") & (1u << 0)), "Himbeeren im Sommer");
        CHECK(months("Papaya") == Season::AllYear && months("Datteln") == 0, "Südfrüchte ganzjährig, Trockenobst ohne Saison");
    }

    out << "\n=== Käse, Fleisch, Pasteten, Tapas 0.9.12 ===\n";
    {
        FoodTable &ft = FoodTable::instance();
        static const QStringList keys{ "emmentaler", "edamer", "cheddar", "schnittkaese", "hartkaese", "parmesan", "camembert", "dreifachrahm", "rotschmier", "blauschimmel", "ziegenkaese", "halloumi", "paneer", "burrata", "pasta_filata", "sauermilchkaese", "kochkaese", "schmelzkaese", "brunost", "hack_rind", "hack_schwein", "mett", "hack_lamm", "hack_lamm_rind", "schweinesteak", "rindersteak", "hammel", "huhn_ganz", "haehnchenbein", "entenbrust", "entenkeule", "gans", "gaensebrust", "gaensekeule", "pastete", "pastete_teig", "leberpastete", "rillettes", "foie_gras", "tortilla_espanola", "ensaladilla_rusa", "jamon_iberico", "patatas_bravas", "croquetas", "calamares_romana", "gazpacho", "gambas_ajillo", "pimientos_padron", "pimientos_piquillo", "albondigas", "chorizo", "blutwurst", "empanada", "huevos_rellenos", "pan_tomate", "papas_arrugadas", "mojo", "patatas_alioli", "sardellen_essig", "ochsenschwanz", "churros", "flan", "crema_catalana", "leche_frita", "arroz_con_leche", "turron", "ente", "gouda", "feta", "mozzarella", "frischkaese", "hackfleisch", "lamm", "haehnchenschenkel", "gefluegel" };
        QStringList clash;
        for (const QString &k : keys) {
            const Food *f = ft.find(k);
            if (!f) {
                clash << QStringLiteral("fehlt: ") + k;
                continue;
            }
            for (const QString &a : f->aliases) {
                const Food *m = ft.match(a);
                if (!m || m->key != f->key) clash << QStringLiteral("%1(%2→%3)").arg(a, f->key, m ? m->key : QStringLiteral("–"));
            }
        }
        CHECK(clash.isEmpty(), "neue Namen eindeutig: " + clash.join(", "));
        const QList<QPair<const char *, const char *>> expect{
            { "Emmentaler", "emmentaler" }, { "geriebener Emmentaler", "emmentaler" }, { "Bergkäse", "hartkaese" }, { "Gruyère", "hartkaese" },
            { "Manchego", "hartkaese" }, { "Gorgonzola", "blauschimmel" }, { "Roquefort", "blauschimmel" }, { "Cheddar", "cheddar" },
            { "Butterkäse", "schnittkaese" }, { "Raclettekäse", "schnittkaese" }, { "Taleggio", "rotschmier" }, { "Limburger", "rotschmier" },
            { "Ziegenkäserolle", "ziegenkaese" }, { "Halloumi", "halloumi" }, { "Harzer Käse", "sauermilchkaese" }, { "Handkäs", "sauermilchkaese" },
            { "Scheiblettenkäse", "schmelzkaese" }, { "Burrata", "burrata" }, { "Provolone", "pasta_filata" }, { "Paneer", "paneer" },
            { "Gouda", "gouda" }, { "geriebener Käse", "gouda" }, { "Parmesan", "parmesan" }, { "Pecorino", "parmesan" }, { "Brie", "camembert" },
            { "Rinderhackfleisch", "hack_rind" }, { "Schweinehack", "hack_schwein" }, { "Lammhackfleisch", "hack_lamm" },
            { "gemischtes Hackfleisch", "hackfleisch" }, { "Hackfleisch", "hackfleisch" }, { "Hackfleisch vom Lamm und Rind", "hack_lamm_rind" },
            { "Rumpsteak", "rindersteak" }, { "Rindersteaks", "rindersteak" }, { "Nackensteaks", "schweinesteak" }, { "Schweinesteak", "schweinesteak" },
            { "Lammkeule", "lamm" }, { "Hammelfleisch", "hammel" }, { "Hähnchenbrustfilet", "gefluegel" }, { "ganzes Hähnchen", "huhn_ganz" },
            { "Suppenhuhn", "huhn_ganz" }, { "Hähnchenkeulen", "haehnchenschenkel" }, { "Hähnchenbeine", "haehnchenbein" },
            { "Ente", "ente" }, { "Entenbrust", "entenbrust" }, { "Entenkeulen", "entenkeule" }, { "Gans", "gans" }, { "Gänsebrust", "gaensebrust" },
            { "Gänsekeulen", "gaensekeule" }, { "Pâté de campagne", "pastete" }, { "Pâté en croûte", "pastete_teig" }, { "Rillettes", "rillettes" },
            { "Foie gras", "foie_gras" }, { "Leberpastete", "leberpastete" }, { "Tortilla de patatas", "tortilla_espanola" },
            { "Patatas bravas", "patatas_bravas" }, { "Croquetas de jamón", "croquetas" }, { "Jamón ibérico", "jamon_iberico" },
            { "Jamón serrano", "rohschinken" }, { "Gazpacho", "gazpacho" }, { "Pimientos de Padrón", "pimientos_padron" },
            { "Albóndigas", "albondigas" }, { "Chorizo", "chorizo" }, { "Morcilla", "blutwurst" }, { "Boquerones en vinagre", "sardellen_essig" },
            { "Sardellen, mariniert", "sardellen_essig" }, { "Flan", "flan" }, { "Turrón", "turron" }, { "Churros", "churros" },
        };
        QStringList wrong;
        for (const auto &e : expect) {
            const Food *f = ft.match(QString::fromUtf8(e.first));
            if (!f || f->key != QLatin1String(e.second)) wrong << QStringLiteral("%1→%2").arg(QString::fromUtf8(e.first), f ? f->key : QStringLiteral("–"));
        }
        CHECK(wrong.isEmpty(), "Käse/Fleisch/Tapas-Namen: " + wrong.join(", "));
        // tierische Gerichte machen ein Rezept nicht vegetarisch bzw. vegan
        auto tagsOf = [](const QStringList &lines) {
            Recipe r;
            r.title = QStringLiteral("Test");
            for (const QString &l : lines) r.ingredients << IngredientParser::parseLine(l);
            Nutrition::analyze(r);
            return Nutrition::suggestTags(r);
        };
        QStringList t = tagsOf({ "200 g Croquetas", "1 Zitrone" });
        CHECK(!t.contains("vegetarisch") && !t.contains("vegan"), "Croquetas nicht vegetarisch: " + t.join(','));
        t = tagsOf({ "2 Flan", "100 g Himbeeren" });
        CHECK(t.contains("vegetarisch") && !t.contains("vegan"), "Flan vegetarisch, nicht vegan: " + t.join(','));
        t = tagsOf({ "300 g Pimientos de Padrón", "2 EL Olivenöl", "1 TL grobes Salz" });
        CHECK(t.contains("vegan"), "Pimientos vegan: " + t.join(','));
        // Ganzes Huhn mit Knochen ist je 100 g magerer gerechnet als Hähnchenkeule (essbarer Anteil)
        CHECK(ft.find("huhn_ganz")->per100.kcal < ft.find("haehnchenschenkel")->per100.kcal && ft.find("huhn_ganz")->piece >= 1000,
              "ganzes Huhn mit Knochen");
    }

    out << "\n=== Rezept von einer Webseite 0.9.12 ===\n";
    {
        CHECK(WebRecipe::isoMinutes("PT1H30M") == 90 && WebRecipe::isoMinutes("PT45M") == 45 && WebRecipe::isoMinutes("P0DT2H") == 120
                  && WebRecipe::isoMinutes("quatsch") == 0, "ISO-Zeiten");
        CHECK(WebRecipe::decodeEntities("Salz &amp; Pfeffer &#8211; ca. &frac12; TL, &lt;b&gt;fett&lt;/b&gt;") == QString::fromUtf8("Salz & Pfeffer – ca. ½ TL, <b>fett</b>"),
              "HTML-Zeichen: " + WebRecipe::decodeEntities("Salz &amp; Pfeffer &#8211; ca. &frac12; TL"));
        CHECK(WebRecipe::addressesIn("siehe https://example.org/rezept/1, und\nhttp://b.de/x?y=1).") == QStringList({ "https://example.org/rezept/1", "http://b.de/x?y=1" }),
              "Adressen aus Text");
        const QString ld = QString::fromUtf8(R"HTML(<html><head><title>Linsen-Dal | Testblog</title>
<meta property="og:site_name" content="Testblog">
<script type="application/ld+json">{"@context":"https://schema.org","@graph":[{"@type":"WebSite","name":"Testblog"},
{"@type":["Recipe"],"name":"Rotes Linsen-Dal &amp; Reis","recipeYield":["4","4 Portionen"],"totalTime":"PT40M",
"image":[{"@type":"ImageObject","url":"/bilder/dal.jpg"}],"author":{"@type":"Person","name":"Anna Test"},
"recipeCategory":"Hauptgericht","recipeCuisine":["Indisch"],"keywords":"vegan, schnell, lecker",
"recipeIngredient":["200 g rote Linsen","1 Zwiebel, fein gewürfelt","400 ml Kokosmilch","1 TL Kurkuma"],
"recipeInstructions":[{"@type":"HowToSection","name":"Dal","itemListElement":[{"@type":"HowToStep","text":"Zwiebel in Öl anschwitzen."},
{"@type":"HowToStep","text":"Linsen, Kurkuma und Kokosmilch zugeben, 20 Minuten köcheln."}]},
{"@type":"HowToStep","text":"Mit Reis servieren &#8211; fertig."}]}]}</script></head><body></body></html>)HTML");
        const WebRecipe::Parsed p = WebRecipe::parseHtml(ld, QUrl("https://www.testblog.de/rezepte/dal/"));
        CHECK(p.ok && p.via == "JSON-LD" && p.parts.title == QString::fromUtf8("Rotes Linsen-Dal & Reis") && p.parts.ingredientLines.size() == 4
                  && p.parts.yield == "4 Portionen" && p.prepMinutes == 40 && p.imageUrl == "https://www.testblog.de/bilder/dal.jpg"
                  && p.parts.categories == QStringList({ "Hauptgericht", "Indisch" }),
              "JSON-LD: " + p.parts.title + " | " + p.parts.yield + " | " + p.imageUrl + " | " + p.parts.categories.join(','));
        CHECK(p.parts.directionLines.join('\n') == QString::fromUtf8("**Dal:**\n\n1. Zwiebel in Öl anschwitzen.\n\n2. Linsen, Kurkuma und Kokosmilch zugeben, 20 Minuten köcheln.\n\n3. Mit Reis servieren – fertig."),
              "JSON-LD Schritte: " + p.parts.directionLines.join(" / "));
        CHECK(p.parts.sourceLines == QStringList({ QString::fromUtf8("Anna Test, Testblog – https://www.testblog.de/rezepte/dal/") }), "Quelle: " + p.parts.sourceLines.join(" / "));
        const Recipe r = WebRecipe::toRecipe(p, QUrl("https://www.testblog.de/rezepte/dal/"));
        CHECK(r.ingredients.size() == 4 && r.ingredients.at(0).unit == "g" && r.ingredients.at(0).food == "linsen" && r.prepMinutes == 40
                  && r.source.contains("testblog.de") && r.servings == 4 && r.hasTag("vegan"),
              "Web-Rezept fertig: " + (r.ingredients.isEmpty() ? QString() : r.ingredients.at(0).food) + " | " + r.source + " | " + r.tags.join(','));
        // englische Seite, Microdata, Schritte als HTML-Text
        const QString md = QString::fromUtf8(R"HTML(<div itemscope itemtype="http://schema.org/Recipe">
<h1 itemprop="name">Pancakes</h1><span itemprop="recipeYield">8 pancakes</span><meta itemprop="totalTime" content="PT25M">
<img itemprop="image" src="https://cdn.example.com/p.jpg">
<li itemprop="recipeIngredient">1 cup all-purpose flour</li><li itemprop="recipeIngredient">2 tbsp sugar</li>
<li itemprop="recipeIngredient">1 cup milk</li><li itemprop="recipeIngredient">1 egg</li>
<div itemprop="recipeInstructions"><p>Whisk everything together.</p><p>Fry in a hot pan until golden.</p></div></div>)HTML");
        const WebRecipe::Parsed q = WebRecipe::parseHtml(md, QUrl("https://example.com/pancakes"));
        CHECK(q.ok && q.via == "Microdata" && q.parts.title == "Pancakes" && q.parts.ingredientLines.size() == 4 && q.prepMinutes == 25
                  && q.parts.directionLines.size() == 3 && q.imageUrl == "https://cdn.example.com/p.jpg",
              "Microdata: " + q.parts.title + " | " + QString::number(q.parts.ingredientLines.size()) + " | " + q.parts.directionLines.join(" / "));
        const Recipe e = WebRecipe::toRecipe(q, QUrl("https://example.com/pancakes"));
        CHECK(e.ingredients.size() == 4 && e.ingredients.at(1).unit == "EL" && e.originalLanguage == "en", "englisches Web-Rezept umgerechnet: "
                  + (e.ingredients.size() > 1 ? e.ingredients.at(1).unit + " " + e.ingredients.at(1).name : QString()));
        const WebRecipe::Parsed none = WebRecipe::parseHtml("<html><body><p>Kein Rezept</p></body></html>", QUrl("https://x.de"));
        CHECK(!none.ok && !none.error.isEmpty(), "Seite ohne Rezept");
        // kaputtes JSON-LD mit rohem Zeilenumbruch in einer Zeichenkette
        const WebRecipe::Parsed raw = WebRecipe::parseHtml(QString::fromUtf8("<script type=\"application/ld+json\">{\"@type\":\"Recipe\",\"name\":\"Test\",\"recipeIngredient\":[\"1 Ei\"],\"recipeInstructions\":\"Ei\nkochen\"}</script>"), QUrl("https://x.de"));
        CHECK(raw.ok && raw.parts.ingredientLines == QStringList({ "1 Ei" }), "JSON-LD mit Zeilenumbruch");
    }

    out << "\n=== Fisch und Meeresfrüchte 0.9.11 ===\n";
    {
        FoodTable &ft = FoodTable::instance();
        // jeder Name eines Fisch-Eintrags landet bei genau diesem Eintrag (keine Überschneidungen)
        QStringList clash;
        for (const Food *f : ft.all()) {
            if (f->category != QLatin1String("fisch")) continue;
            for (const QString &a : f->aliases) {
                const Food *m = ft.match(a);
                if (!m || m->key != f->key) clash << QStringLiteral("%1(%2→%3)").arg(a, f->key, m ? m->key : QStringLiteral("–"));
            }
        }
        CHECK(clash.isEmpty(), "Fischnamen eindeutig: " + clash.join(", "));
        // auch nach dem Normalisieren (Füllwörter fallen weg) darf kein Fischname bei zwei Einträgen landen –
        // sonst entscheidet die zufällige Reihenfolge der Tabelle
        QHash<QString, QString> normOwner;
        QStringList normClash;
        for (const Food *f : ft.all()) {
            for (const QString &a : f->aliases) {
                const QString n = FoodTable::normalize(a);
                const QString prev = normOwner.value(n);
                if (!prev.isEmpty() && prev != f->key && (f->category == QLatin1String("fisch") || ft.find(prev)->category == QLatin1String("fisch")))
                    normClash << QStringLiteral("%1: %2/%3").arg(a, prev, f->key);
                normOwner.insert(n, f->key);
            }
        }
        CHECK(normClash.isEmpty(), "Fischnamen nach dem Normalisieren eindeutig: " + normClash.join(", "));
        const QList<QPair<const char *, const char *>> expect{
            { "Störfilet", "stoer" }, { "Kabeljau-Loins", "kabeljau" }, { "Skreifilet", "kabeljau" }, { "Dorschfilets", "kabeljau" },
            { "Meermandeln", "venusmuscheln" }, { "Miesmuscheln", "miesmuscheln" }, { "Miesmuscheln, ausgelöst", "muschelfleisch" },
            { "ausgelöste Miesmuscheln", "muschelfleisch" }, { "Entenmuscheln (Percebes)", "entenmuscheln" }, { "Grünschalmuscheln", "gruenlippmuscheln" },
            { "Austern", "austern" }, { "Jakobsmuscheln", "jakobsmuscheln" }, { "Vongole", "venusmuscheln" }, { "Bacalao", "stockfisch" },
            { "Zanderfilets", "zander" }, { "Eglifilets", "zander" }, { "Felchenfilets", "felchen" }, { "Rotbarschfilet", "rotbarsch" },
            { "Seezungenfilets", "seezunge" }, { "Matjesfilets", "hering_mariniert" }, { "Ölsardinen", "sardinen_oel" }, { "Sardellenfilets", "sardellen" },
            { "Thunfisch in Öl", "thunfisch_oel" }, { "Thunfisch", "thunfisch" }, { "Thunfischsteak", "thunfisch_frisch" }, { "Pangasiusfilet", "pangasius" },
            { "Calamari", "tintenfisch" }, { "Pulpo", "oktopus" }, { "Hummerschwänze", "hummer" }, { "Lachsfilet", "lachs" }, { "Wildlachsfilet", "wildlachs" },
        };
        QStringList wrong;
        for (const auto &e : expect) {
            const Food *f = ft.match(QString::fromUtf8(e.first));
            if (!f || f->key != QLatin1String(e.second)) wrong << QStringLiteral("%1→%2").arg(QString::fromUtf8(e.first), f ? f->key : QStringLiteral("–"));
        }
        CHECK(wrong.isEmpty(), "Fisch- und Muschelnamen: " + wrong.join(", "));
        // entscheidende Beschreibung im Zusatz
        {
            Recipe z;
            z.title = QStringLiteral("Test");
            for (const char *l : { "200 g Muscheln, ausgelöst", "150 g Thunfisch, frisch", "300 g Kabeljaufilet, Salz und Pfeffer", "6 Jakobsmuscheln, ausgelöst" })
                z.ingredients << IngredientParser::parseLine(QString::fromUtf8(l));
            Nutrition::analyze(z);
            CHECK(z.ingredients.at(0).food == "muschelfleisch" && z.ingredients.at(1).food == "thunfisch_frisch"
                      && z.ingredients.at(2).food == "kabeljau" && z.ingredients.at(3).food == "jakobsmuscheln",
                  "Zusatz entscheidet: " + z.ingredients.at(0).food + "," + z.ingredients.at(1).food + "," + z.ingredients.at(2).food + "," + z.ingredients.at(3).food);
        }
        // Miesmuscheln mit Schale: 1 kg ≈ 260 kcal (essbarer Anteil rund 30 %)
        CHECK(ft.find("miesmuscheln") && ft.find("miesmuscheln")->per100.kcal < 40 && ft.find("muschelfleisch")->per100.kcal > 70, "Muscheln mit/ohne Schale");
        // Stör/Meermandeln machen ein Rezept nicht vegetarisch – auch ohne Tabelleneintrag am Namen erkannt
        auto mkr = [](const QStringList &lines) {
            Recipe r;
            r.title = QStringLiteral("Test");
            for (const QString &l : lines) r.ingredients << IngredientParser::parseLine(l);
            Nutrition::analyze(r);
            return r;
        };
        QStringList t = Nutrition::suggestTags(mkr({ "400 g Störfilet", "300 g Zucchini", "1 Zitrone" }));
        CHECK(t.contains("fisch") && !t.contains("vegetarisch"), "Stör ist Fisch: " + t.join(','));
        t = Nutrition::suggestTags(mkr({ "500 g Meermandeln", "200 g Spaghetti", "2 Knoblauchzehen" }));
        CHECK(t.contains("fisch") && !t.contains("vegetarisch"), "Meermandeln sind Meeresfrüchte: " + t.join(','));
        Recipe unk;
        unk.title = QStringLiteral("Test");
        unk.ingredients << IngredientParser::parseLine("300 g Hausenfilet vom Sterlet") << IngredientParser::parseLine("200 g Kartoffeln");
        t = Nutrition::suggestTags(unk);
        CHECK(!t.contains("vegetarisch"), "Sterlet am Namen erkannt: " + t.join(','));
        // Saison: außerhalb der Laichzeit
        auto months = [](const char *name) {
            Ingredient i;
            i.name = QString::fromUtf8(name);
            return Season::monthsFor(i);
        };
        const Season::Months feb = 1u << 1, mar = 1u << 2, nov = 1u << 10, jan = 1u << 0, jul = 1u << 6;   // Bits 0 = Januar
        CHECK((months("Kabeljaufilet") & nov) && !(months("Kabeljaufilet") & (feb | mar)), "Kabeljau: Herbst ja, Laichzeit nein");
        CHECK((months("Seelachsfilet") & jul) && !(months("Seelachsfilet") & (jan | feb | mar)), "Seelachs: nicht Januar–April");
        CHECK(months("Skrei") & feb, "Skrei im Winter");
        CHECK((months("Miesmuscheln") & nov) && !(months("Miesmuscheln") & jul), "Muscheln in Monaten mit r");
        CHECK(months("Räucherlachs") == 0 && months("Matjesfilet") == Season::Months((1u << 5) | (1u << 6) | (1u << 7)), "Räucherfisch ohne Saison, Matjes Juni–Aug.");
        CHECK(months("Pangasiusfilet") == Season::AllYear, "Zuchtfisch ganzjährig");
    }

    out << "\n=== Lebensmittel 0.9.8: Schweizerdeutsch, Tippfehler, Küchenhelfer, Aufräumen ===\n";
    {
        FoodTable &ft = FoodTable::instance();
        const QList<QPair<const char *, const char *>> expect{
            { "Peterli", "kraeuter" }, { "Rüebli", "moehre" }, { "Bundrüebli", "moehre" }, { "Wirz", "weisskohl" }, { "Kefen", "erbsen" },
            { "Randen", "rote_bete" }, { "Champignon", "champignons" }, { "Nelke", "gewuerze" }, { "Mandel", "mandeln" },
            { "Pfefffer", "pfeffer" }, { "Puderzucekr", "puderzucker" }, { "Pouletbrüstchen", "gefluegel" }, { "Stubenküken", "huhn_ganz" }, { "Bambussprossen", "bambussprossen" },
            { "Sojasprossen", "sprossen" }, { "Glutamat", "glutamat" }, { "Eiweiá", "eiweiss" }, { "Reispapier", "reispapier" },
            { "Suppenknochen", "knochen" }, { "Lachstatar", "lachs" }, { "Kokosfleisch", "kokosnuss_frisch" }, { "Gewürze", "gewuerze" },
        };
        QStringList wrong;
        for (const auto &e : expect) {
            const Food *f = ft.match(QString::fromUtf8(e.first));
            if (!f || f->key != QLatin1String(e.second)) wrong << QStringLiteral("%1→%2").arg(QString::fromUtf8(e.first), f ? f->key : QStringLiteral("–"));
        }
        CHECK(wrong.isEmpty(), "neue Namen: " + wrong.join(", "));
        CHECK(FoodTable::isNonFood("Backpapier") && FoodTable::isNonFood("Holzspieße") && FoodTable::isNonFood("Papierbackförmchen")
                  && FoodTable::isNonFood("Wok") && !FoodTable::isNonFood("Reispapier") && !FoodTable::isNonFood("Zitronentörtchen"),
              "Küchenhelfer");
        CHECK(Importers::repairMojibake("Weiáe Lebkuchen mit Nuá und Crème fraŒche") == QStringLiteral("Weiße Lebkuchen mit Nuß und Crème fraîche")
                  && Importers::repairMojibake("Rostbraten von Csángó") == QStringLiteral("Rostbraten von Csángó"),
              "DOS-Zeichen");
        Recipe t;
        t.source = QStringLiteral("Kochbuch");
        auto add = [&t](const QString &line) { t.ingredients << IngredientParser::parseLine(line); };
        add("2 Zwiebeln");
        add("in dünnen Scheiben");
        add("MITTAGESSEN");
        add("200 g Möhren");
        add("Erfasst von Rene Gagnaux");
        add("Pro Portion 44 g E, 24 g F, 17 g KH = 471 kcal");
        add("Backpapier");
        const int n = Importers::tidyIngredients(t);
        CHECK(n == 4 && t.ingredients.size() == 4 && t.ingredients[0].note.contains("in dünnen Scheiben") && t.ingredients[1].heading
                  && t.source.contains("Gagnaux") && t.instructions.contains("471 kcal") && t.ingredients[3].name == "Backpapier",
              QStringLiteral("Zutaten aufräumen (%1 Änderungen): ").arg(n) + t.ingredientsText().replace('\n', " | "));
    }

    out << "\n=== Meeresfrüchte, hochkalorisch, Tag-Namen ===\n";
    {
        auto dish = [](const QString &main, double servings = 2) {
            Recipe r;
            r.title = QStringLiteral("Test");
            r.servings = servings;
            for (const char *v : { "Kartoffeln", "Zwiebeln", "Olivenöl", "Petersilie", "Tomaten" }) {
                Ingredient i;
                i.amount = 100;
                i.unit = QStringLiteral("g");
                i.name = QString::fromUtf8(v);
                r.ingredients << i;
            }
            Ingredient s;
            s.amount = 200;
            s.unit = QStringLiteral("g");
            s.name = main;
            r.ingredients << s;
            Nutrition::analyze(r);
            return r;
        };
        QStringList wrong;
        for (const char *n : { "Nordseekrabben", "Miesmuscheln", "Jakobsmuscheln", "Tintenfischringe", "Kalmar", "Hummerschwänze", "Kaisergranat",
                               "Meeresfrüchte-Mischung", "Fischsauce", "Austernsauce", "Sardellenfilets", "Rollmops", "Bückling", "Seeteufel",
                               "Krabbenchips", "Dashi", "Scallops", "Prawns", "Mussels", "Plaice" }) {
            const Recipe r = dish(QString::fromUtf8(n));
            const QStringList tags = Nutrition::suggestTags(r);
            if (tags.contains("vegetarisch") || tags.contains("vegan") || !Nutrition::containsAnimal(r)) wrong << QString::fromUtf8(n);
        }
        CHECK(wrong.isEmpty(), "Meeresfrüchte nicht vegetarisch: " + wrong.join(","));
        CHECK(!Nutrition::containsAnimal(dish(QStringLiteral("Noriblätter"))), "Nori ist kein Fisch");
        for (const char *n : { "Austernpilze", "Kapern", "Kokosmilch", "Kräuterseitlinge" }) {
            const QStringList tags = Nutrition::suggestTags(dish(QString::fromUtf8(n)));
            CHECK(tags.contains("vegetarisch"), QString::fromUtf8(n) + " bleibt vegetarisch: " + tags.join(","));
        }
        Recipe fix = dish(QStringLiteral("Miesmuscheln"));
        fix.tags = QStringList{ QStringLiteral("vegetarisch"), QStringLiteral("vegan") };
        Nutrition::applyTagSuggestions(fix);
        CHECK(!fix.hasTag("vegetarisch") && !fix.hasTag("vegan") && fix.hasTag("fisch"), "falsches „vegetarisch“ korrigiert: " + fix.tags.join(","));

        // hochkalorisch nach Richtwert je Portion und Mahlzeitart
        CHECK(MealTypes::recommendedKcal(MealTypes::Main) == 800 && MealTypes::recommendedKcal(MealTypes::Dessert) == 300
                  && MealTypes::recommendedKcal(MealTypes::Light | MealTypes::Main) == 800 && MealTypes::recommendedKcal(MealTypes::Light) == 600,
              "Richtwerte je Mahlzeitart");
        Recipe h;
        h.servings = 4;
        h.nutrition.perServing.kcal = 700;
        CHECK(!MealTypes::isHighCalorie(h, MealTypes::Main) && MealTypes::isHighCalorie(h, MealTypes::Light)
                  && MealTypes::isHighCalorie(h, MealTypes::Dessert),
              "700 kcal: Hauptgericht nein, leichte Mahlzeit/Dessert ja");
        h.nutrition.perServing.kcal = 900;
        CHECK(MealTypes::isHighCalorie(h, MealTypes::Main) && !MealTypes::isHighCalorie(h, MealTypes::Basic), "900 kcal Hauptgericht; Grundrezept nie");
        h.servings = 1;
        CHECK(!MealTypes::isHighCalorie(h, MealTypes::Baking), "ganzer Kuchen als 1 Portion zählt nicht");
        h.servings = 0;
        CHECK(!MealTypes::isHighCalorie(h, MealTypes::Main), "ohne Portionsangabe nie");

        CHECK(RecipeHtml::tagLabel("leichte mahlzeit") == QStringLiteral("leichte Mahlzeit") && RecipeHtml::tagLabel("vegan") == "Vegan", "Tag-Namen");
    }

    out << "\n=== Nährwerttabelle: jeder Name führt zu seinem Eintrag 1.0.2 ===\n";
    {
        FoodTable &ft = FoodTable::instance();
        QStringList wrong;
        for (const Food *f : ft.all()) {
            if (!ft.isBuiltin(f->key)) continue;
            QStringList names = f->aliases;
            names << f->name;
            for (const QString &a : names) {
                const Food *m = ft.match(a);
                if (!m || m->key != f->key) wrong << QStringLiteral("%1 (%2→%3)").arg(a, f->key, m ? m->key : QStringLiteral("–"));
            }
        }
        CHECK(wrong.isEmpty(), QStringLiteral("%1 Namen führen woandershin: ").arg(wrong.size()) + wrong.join(", "));
        const QList<QPair<const char *, const char *>> expect{
            { "Tomaten", "tomate" }, { "reife Tomaten", "tomate" }, { "Erbsen", "erbsen" }, { "Erbsen, tiefgekühlt", "erbsen" },
            { "getrocknete Tomaten", "getrocknete_tomaten" }, { "Pfefferkörner", "pfeffer" },
        };
        QStringList bad;
        for (const auto &e : expect) {
            const Food *f = ft.match(QString::fromUtf8(e.first));
            if (!f || f->key != QLatin1String(e.second)) bad << QStringLiteral("%1→%2").arg(QString::fromUtf8(e.first), f ? f->key : QStringLiteral("–"));
        }
        CHECK(bad.isEmpty(), "häufige Zutaten: " + bad.join(", "));
    }

    out << "\n=== Säure-Basen-Fasten 0.9.22 ===\n";
    {
        auto make = [](const QStringList &lines) {
            Recipe r;
            r.title = QStringLiteral("Test");
            r.servings = 2;
            for (const QString &l : lines) r.ingredients << IngredientParser::parseLine(l);
            Nutrition::analyze(r);
            return r;
        };
        struct Case { QStringList lines; bool want; const char *what; };
        const QList<Case> cases{
            { { "500 g Kartoffeln", "300 g Brokkoli", "1 Zwiebel", "2 EL Olivenöl", "Salz", "Pfeffer", "1 Bund Petersilie" }, true, "Gemüse-Kartoffel-Pfanne" },
            { { "1 Kopf Blumenkohl", "2 Möhren", "500 ml Gemüsebrühe", "1 Stück Ingwer", "1 TL Kurkuma", "Wasser" }, true, "Gemüsesuppe mit Gemüsebrühe" },
            { { "2 Äpfel", "100 g Heidelbeeren", "1 Banane", "20 g Mandeln", "1 EL Leinsamen", "1 EL Zitronensaft" }, true, "Obstsalat mit Mandeln" },
            { { "200 g Feldsalat", "1 Avocado", "1 EL Apfelessig", "2 EL Leinöl", "1 EL Kürbiskerne" }, true, "Salat mit Apfelessig und Leinöl" },
            { { "1 Butternutkürbis", "1 Zwiebel", "1 EL Olivenöl", "1 Prise Salz" }, true, "Butternut ist kein Butter" },
            { { "500 g Kartoffeln", "50 g Butter", "Salz" }, false, "Butter" },
            { { "300 g Spinat", "2 Eier", "Salz" }, false, "Eier" },
            { { "200 g Nudeln", "2 Tomaten", "Basilikum" }, false, "Nudeln" },
            { { "1 Zucchini", "100 g Feta" }, false, "Käse" },
            { { "2 Möhren", "500 ml Hühnerbrühe" }, false, "Hühnerbrühe" },
            { { "200 g Champignons", "100 g Speck" }, false, "Speck" },
            { { "2 Äpfel", "2 EL Honig" }, false, "Honig" },
            { { "2 Äpfel", "50 g Walnüsse" }, false, "Walnüsse" },
            { { "300 g Rote Bete", "1 EL Balsamico-Essig" }, false, "Balsamico" },
            { { "200 g Kichererbsen", "1 Paprika" }, false, "Hülsenfrüchte" },
            { { "1 Paprika", "100 g Tamarillo-Chutney-Spezialmischung XY" }, false, "unbekannte Zutat" },
            { { "1 Dose Tomaten", "1 Zwiebel" }, false, "Konserve" },
        };
        QStringList wrong;
        for (const Case &c : cases) {
            Recipe r = make(c.lines);
            QStringList why;
            const bool got = Basenfasten::qualifies(r, &why);
            if (got != c.want) wrong << QStringLiteral("%1 (%2: %3)").arg(QString::fromUtf8(c.what), got ? "ja" : "nein", why.join("; "));
        }
        CHECK(wrong.isEmpty(), "Basenfasten-Einordnung: " + wrong.join(" | "));
        Recipe r = make({ "500 g Kartoffeln", "1 Zwiebel" });
        CHECK(Basenfasten::applyTag(r) == 1 && r.hasTag("säure-basen-fasten") && Basenfasten::applyTag(r) == 0, "Tag gesetzt, zweites Mal unverändert");
        r.ingredients << IngredientParser::parseLine("200 ml Sahne");
        Nutrition::analyze(r);
        CHECK(Basenfasten::applyTag(r) == 1 && !r.hasTag("säure-basen-fasten"), "Tag entfernt, wenn nicht mehr passend");
        CHECK(RecipeHtml::tagLabel("säure-basen-fasten") == "Säure-Basen-Fasten", "Anzeige " + RecipeHtml::tagLabel("säure-basen-fasten"));
    }

    out << "\n=== Kalb: Innereien, Haxe, Brust 0.9.21 ===\n";
    {
        FoodTable &ft = FoodTable::instance();
        QStringList clash;
        for (const char *k : { "kalbfleisch", "kalbsleber", "kalbsniere", "kalbszunge", "kalbsbries", "kalbshaxe", "kalbsbrust", "rindfleisch", "gefluegelleber" }) {
            const Food *f = ft.find(QLatin1String(k));
            if (!f) { clash << QStringLiteral("fehlt: ") + k; continue; }
            for (const QString &a : f->aliases) {
                const Food *m = ft.match(a);
                if (!m || m->key != f->key) clash << QStringLiteral("%1(%2→%3)").arg(a, f->key, m ? m->key : QStringLiteral("–"));
            }
        }
        CHECK(clash.isEmpty(), "Kalb-Namen eindeutig: " + clash.join(", "));
        const QList<QPair<const char *, const char *>> expect{
            { "Kalbsschnitzel", "kalbfleisch" }, { "Kalbfleisch", "kalbfleisch" }, { "Kalbsfilet", "kalbfleisch" }, { "Kalbsherz", "kalbfleisch" },
            { "Kalbsleber", "kalbsleber" }, { "Kalbsleberscheiben", "kalbsleber" }, { "calf liver", "kalbsleber" }, { "Kalbsnieren", "kalbsniere" },
            { "Kalbszunge", "kalbszunge" }, { "Kalbsbries", "kalbsbries" }, { "Kalbsmilken", "kalbsbries" }, { "Kalbshaxe", "kalbshaxe" },
            { "Kalbsbeinscheiben", "kalbshaxe" }, { "Ossobuco", "kalbshaxe" }, { "veal shank", "kalbshaxe" }, { "Kalbsbrust", "kalbsbrust" },
            { "Hühnerleber", "gefluegelleber" }, { "Rinderbraten", "rindfleisch" }, { "Beinscheibe", "rindfleisch" },
        };
        QStringList wrong;
        for (const auto &e : expect) {
            const Food *f = ft.match(QString::fromUtf8(e.first));
            if (!f || f->key != QLatin1String(e.second)) wrong << QStringLiteral("%1→%2").arg(QString::fromUtf8(e.first), f ? f->key : QStringLiteral("–"));
        }
        CHECK(wrong.isEmpty(), "Kalb-Zuordnung: " + wrong.join(", "));
        const Food *zunge = ft.find("kalbszunge"), *mager = ft.find("kalbfleisch"), *leber = ft.find("kalbsleber");
        CHECK(zunge && mager && leber && zunge->per100.fat > 3 * mager->per100.fat && leber->per100.carbs > 0, "Zunge fetter, Leber mit Kohlenhydraten");
    }

    out << "\n=== Registrierungsschlüssel 0.9.19 ===\n";
    {
        const QByteArray raw = QByteArray::fromHex("00ff10a5c3");
        CHECK(License::decodeBase32(License::encodeBase32(raw)) == raw, "Base32 hin und zurück");
        QByteArray sk, pk;
        CHECK(License::keyPair(QByteArray(32, 'S'), &sk, &pk) && sk.size() == 64 && pk.size() == 32, "Schlüsselpaar aus Seed");
        QByteArray sk2, pk2;
        License::keyPair(QByteArray(32, 'S'), &sk2, &pk2);
        CHECK(pk == pk2, "gleicher Seed, gleicher öffentlicher Schlüssel");
        CHECK(License::randomSeed() != License::randomSeed() && License::randomSeed().size() == 32, "Zufallsseed");
        const QString key = License::makeKey(sk, QStringLiteral("  Erika@Beispiel.DE "), 42, QDate(2026, 11, 17));
        CHECK(key.startsWith("VM1-") && key.size() == 4 + 111 + 22, "Schlüsselformat: " + QString::number(key.size()) + " " + key.left(30));
        License::Info i = License::verify(QStringLiteral("erika@beispiel.de"), key, pk);
        CHECK(i.valid && i.serial == 42 && i.issued == QDate(2026, 11, 17) && i.email == "erika@beispiel.de", "gültig: " + i.error);
        // tolerant beim Eingeben: klein, ohne Bindestriche, mit Umbrüchen, O statt 0
        QString sloppy = key.toLower();
        sloppy.remove('-');
        sloppy.insert(40, "\n  ");
        sloppy.replace("0", "o");
        CHECK(License::verify("ERIKA@beispiel.de", "vm1" + sloppy.mid(3), pk).valid, "tolerante Eingabe");
        CHECK(!License::verify("max@beispiel.de", key, pk).valid, "andere E-Mail-Adresse abgelehnt");
        QString tampered = key;
        tampered[10] = tampered[10] == QChar('A') ? QChar('B') : QChar('A');
        CHECK(!License::verify("erika@beispiel.de", tampered, pk).valid, "veränderter Schlüssel abgelehnt");
        QByteArray skOther, pkOther;
        License::keyPair(QByteArray(32, 'X'), &skOther, &pkOther);
        CHECK(!License::verify("erika@beispiel.de", License::makeKey(skOther, "erika@beispiel.de", 42, QDate(2026, 11, 17)), pk).valid,
              "fremdes Schlüsselpaar abgelehnt");
        CHECK(!License::verify("erika@beispiel.de", key, pk, QSet<int>{ 42 }).valid && License::verify("erika@beispiel.de", key, pk, QSet<int>{ 7 }).valid,
              "Sperrliste");
        CHECK(License::makeKey(sk, "a@b.de", 0, QDate(2026, 1, 1)).isEmpty() && License::makeKey(sk, "a@b.de", License::kMaxSerial + 1, QDate(2026, 1, 1)).isEmpty(),
              "Seriennummer nur 1–10000");
        CHECK(!License::verify("a@b.de", "VM1-ABC", pk).valid && !License::verify("a@b.de", "XYZ-123", pk).valid && !License::verify("", key, pk).valid,
              "unvollständige und fremde Eingaben");
        // Registrierungsschreiben einfügen
        QString em, k;
        const QString letter = QStringLiteral("Hallo Erika,\n\nE-Mail: erika@beispiel.de\nSchlüssel:\n") + key.left(60) + "\n" + key.mid(60) + "\n\nViele Grüße\nMicha";
        CHECK(License::parsePasted(letter, &em, &k) && em == "erika@beispiel.de" && License::verify(em, k, pk).valid, "Registrierungsschreiben auswerten: " + k.left(20));
        // eingebauter Prüfschlüssel: Platzhalter akzeptiert nichts
        if (!License::hasPublicKey())
            CHECK(!License::check("erika@beispiel.de", key).valid && License::check("erika@beispiel.de", key).error.contains("Prüfschlüssel"),
                  "ohne eingebauten Prüfschlüssel kein Schlüssel gültig");
    }

    out << "\n=== Datenbank prüfen 0.9.18 ===\n";
    {
        QTemporaryDir tmpc;
        RecipeDb &db = RecipeDb::instance();
        CHECK(db.create(tmpc.filePath(QStringLiteral("check")), QStringLiteral("Check")), "Prüf-Datenbank");
        auto imgB64 = [](int w, int h, const char *fmt) {
            QImage im(w, h, QImage::Format_RGB32);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) im.setPixel(x, y, qRgb((x * 7 + y) & 255, (x ^ y) & 255, (x * y) & 255));   // schwer komprimierbar
            QByteArray b;
            QBuffer buf(&b);
            buf.open(QIODevice::WriteOnly);
            im.save(&buf, fmt, 95);
            return QString::fromLatin1(b.toBase64());
        };
        auto add = [&](const QString &title, const QString &image) {
            Recipe r;
            r.title = title;
            r.ingredients << IngredientParser::parseLine(QStringLiteral("100 g Mehl"));
            r.image = image;
            db.save(r);
            return r.id;
        };
        const QString okId = add(QStringLiteral("Klein"), imgB64(300, 200, "JPEG"));
        const QString bigId = add(QStringLiteral("Groß"), imgB64(2400, 1600, "JPEG"));
        const QString brokenId = add(QStringLiteral("Kaputtes Foto"), QStringLiteral("QUJDREVG"));
        Recipe empty;
        db.save(empty);
        const QString dir = db.recipesFolder();
        { QFile f(dir + "/kaputt.vmr"); f.open(QIODevice::WriteOnly); f.write("{ das ist kein Rezept"); }
        { QFile f(dir + "/leer.vmr"); f.open(QIODevice::WriteOnly); }
        { QFile f(dir + "/rest.vmr.tmp"); f.open(QIODevice::WriteOnly); f.write("x"); }
        const DbCheck::Report rep = DbCheck::analyze();
        CHECK(rep.files == 6 && rep.corrupt.size() == 2 && rep.strays == QStringList({ "rest.vmr.tmp" }) && rep.empty == QStringList({ empty.id })
                  && rep.brokenImages == QStringList({ brokenId }) && rep.bigImages.size() == 1 && rep.bigImages.first().id == bigId
                  && rep.bigImages.first().size == QSize(2400, 1600),
              QStringLiteral("Befund: %1 Dateien, %2 unlesbar, %3 fremd, %4 leer, %5 Foto kaputt, %6 groß")
                  .arg(rep.files).arg(rep.corrupt.size()).arg(rep.strays.size()).arg(rep.empty.size()).arg(rep.brokenImages.size()).arg(rep.bigImages.size()));
        CHECK(!rep.clean(), "Befund nicht sauber");
        DbCheck::Actions act;
        act.moveEmpty = true;
        const DbCheck::Result res = DbCheck::apply(rep, act);
        CHECK(res.shrunk == 1 && res.savedBytes > 0 && res.imagesRemoved == 1 && res.moved == 4 && res.errors.isEmpty(),
              QStringLiteral("Behoben: %1 verkleinert (%2), %3 Fotos entfernt, %4 verschoben, Fehler: %5")
                  .arg(res.shrunk).arg(DbCheck::sizeText(res.savedBytes)).arg(res.imagesRemoved).arg(res.moved).arg(res.errors.join("; ")));
        CHECK(QDir(res.sortedFolder).entryList(QDir::Files).size() == 4 && res.sortedFolder.contains("aussortiert"), "aussortierte Dateien erhalten");
        Recipe big;
        db.load(bigId, &big);
        QImage shrunk;
        shrunk.loadFromData(QByteArray::fromBase64(big.image.toLatin1()));
        CHECK(shrunk.width() == 1000 && qAbs(shrunk.height() - 667) <= 1, QStringLiteral("Foto verkleinert auf %1×%2").arg(shrunk.width()).arg(shrunk.height()));
        Recipe ok;
        db.load(okId, &ok);
        CHECK(db.count() == 3 && db.summary(okId) && !ok.image.isEmpty(), "Inhaltsverzeichnis neu, kleines Foto unverändert");
        CHECK(DbCheck::analyze().clean(), "zweite Prüfung sauber");
        CHECK(DbCheck::sizeText(1536) == "2 KB" && DbCheck::sizeText(5 * 1024 * 1024 + 300 * 1024) == "5,3 MB", "Größenangaben: " + DbCheck::sizeText(5 * 1024 * 1024 + 300 * 1024));
        db.close();
    }

    out << "\n" << (g_fail ? QStringLiteral("%1 Fehler").arg(g_fail) : QStringLiteral("Alle Prüfungen bestanden")) << "\n";
    return g_fail ? 1 : 0;
}
