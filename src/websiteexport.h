// ViviaMeals – Rezeptsammlung als Website exportieren (HTML5 + PHP)
//
// Erzeugt einen Ordner, der nur noch auf den eigenen Webserver hochgeladen werden muss:
//   index.html            Startseite mit Themen-Menü (Tags) und allen Rezepten
//   themen/<thema>.html   eine Seite je Thema (vegan, backen, desserts …)
//   rezepte/<name>.html   eine Seite je Rezept (Foto, Zutaten, Zubereitung, Nährwerte)
//   bilder/               Rezeptfotos (JPEG)
//   suche.php             Suche auf dem Server (Titel, Zutaten, Themen) – PHP 7.4 oder neuer
//   daten/rezepte.json    Suchindex (auch für die Sofortsuche per JavaScript ohne PHP)
//   assets/               style.css, suche.js, Logo
//   sitemap.xml           Sitemap für Suchmaschinen (nur mit Adresse der Website, siehe Options::siteUrl)
//   robots.txt            Hinweise für Suchmaschinen: suche.php nicht indexieren, Ort der Sitemap
// Suchmaschinenfreundlich (SEO): Beschreibung je Seite, Canonical-Adresse, Open Graph/Twitter-Vorschau,
// schema.org/Recipe als JSON-LD auf jeder Rezeptseite (Zutaten, Schritte, Zeit, Kalorien, vegan/vegetarisch).
//   impressum.html        Impressum (§ 5 DDG, § 18 Abs. 2 MStV) aus den Angaben im Export-Dialog
//   datenschutz.html      Datenschutzhinweise (DSGVO), passend zur erzeugten Website: statisch, ohne
//                         Cookies, Tracking oder eingebundene Fremdinhalte; Server-Logdateien des Hosters
// Die Texte sind Muster nach deutschem Recht und keine Rechtsberatung.
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 (siehe LICENSE)
#pragma once

#include <QDate>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

struct Recipe;

namespace WebsiteExport {

// Persönliche Angaben für Impressum und Datenschutzhinweise
struct Legal {
    bool enabled = true;     // Impressum und Datenschutz erzeugen und verlinken
    QString name;            // Name bzw. Betreiber (Pflicht)
    QString street;          // Straße und Hausnummer (Pflicht)
    QString zipCity;         // PLZ und Ort (Pflicht)
    QString country;         // optional, z. B. „Deutschland“
    QString email;           // Pflicht
    QString phone;           // optional
    QString responsible;     // verantwortlich nach § 18 Abs. 2 MStV; leer = Betreiber
    QString hoster;          // Webhoster mit Anschrift, optional
    QStringList missing() const;   // Namen fehlender Pflichtangaben
};

// Spendenhinweis nach der Zubereitung jedes Rezepts: Trennlinie, Text und Schaltfläche „Mit PayPal spenden“.
// Die Schaltfläche ist ein einfacher Link (eigenes CSS, nichts von PayPal eingebunden) – die
// Datenschutzhinweise bleiben damit „ohne Fremdinhalte“ und erhalten nur einen Abschnitt dazu.
struct Donation {
    bool enabled = false;
    QString text;            // leer = defaultDonationText()
    QString url;             // PayPal.me-Adresse, z. B. https://www.paypal.me/name
};

QString defaultDonationText();
// „paypal.me/name“, „www.paypal.me/name“, „https://paypal.me/name/5“ … → https://www.paypal.me/name[/…];
// auch paypal.com-Adressen (z. B. Spendenlinks). Leer, wenn es keine gültige PayPal-Adresse ist.
QString normalizedPayPalUrl(const QString &url);

// „rezepte.beispiel.de“, „https://www.beispiel.de/rezepte/index.html“ … → https://…/ mit Schrägstrich am Ende.
// Leer, wenn es keine gültige http(s)-Adresse mit Domain ist.
QString normalizedSiteUrl(const QString &url);

struct Options {
    QString title = QStringLiteral("Meine Rezepte");
    QString siteUrl;             // öffentliche Adresse der Website; leer = keine sitemap.xml, keine absoluten Adressen
    QString subtitle;
    QString author;
    bool nutrition = true;
    QStringList onlyIds;         // leer = alle Rezepte der Datenbank
    Legal legal;
    Donation donation;
};

// Spendenblock für das Ende einer Rezeptseite (leer, wenn abgeschaltet oder Adresse ungültig)
QString donationHtml(const Options &opt);

// SEO-Bausteine (auch für Tests)
// Kurzbeschreibung eines Rezepts für <meta name="description"> (höchstens ~155 Zeichen)
QString recipeDescription(const Recipe &r);
// schema.org/Recipe als JSON (ohne <script>); imageUrl/pageUrl dürfen leer oder relativ sein
QString recipeJsonLd(const Recipe &r, const Options &opt, const QString &imageUrl, const QString &pageUrl);
// sitemap.xml aus Einträgen (Pfad relativ zur Website, Datum der letzten Änderung oder ungültig)
struct SitemapEntry { QString path; QDate lastmod; };
QString sitemapXml(const QString &baseUrl, const QList<SitemapEntry> &entries);
QString robotsTxt(const QString &baseUrl);

// Inhalt (für <main>) der beiden Rechtsseiten – auch für Tests
QString impressumBody(const Options &opt);
QString datenschutzBody(const Options &opt);
QString obfuscatedMail(const QString &email);   // E-Mail als HTML-Zeichenreferenzen (erschwert Adresssammler)

// Fortschritt: (erledigt, gesamt) – Rückgabe false bricht ab
bool exportSite(const QString &folder, const Options &opt, QString *error = nullptr,
                const std::function<bool(int, int)> &progress = {});

QString slug(const QString &text);

} // namespace WebsiteExport
