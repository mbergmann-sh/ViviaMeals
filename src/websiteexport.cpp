// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 (siehe LICENSE)
#include "websiteexport.h"
#include "recipedb.h"
#include "recipehtml.h"
#include "markup.h"
#include "recipe.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>

namespace WebsiteExport {

namespace {

QString tr(const char *s) { return QCoreApplication::translate("WebsiteExport", s); }
QString esc(const QString &s) { return s.toHtmlEscaped(); }

bool writeText(const QString &path, const QString &text, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("%1: %2").arg(path, f.errorString());
        return false;
    }
    f.write(text.toUtf8());
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

// Produktseite von ViviaMeals – „ViviaMeals“ im Menü und in der Fußzeile verweist dorthin
const char *kProductUrl = "https://portfolio.mbergmann-sh.de/article/viviameals-rezeptverwaltung-fuer-windows-download";

QString productLink(const QString &cls = QString())
{
    return QStringLiteral("<a%1 href=\"%2\" target=\"_blank\" rel=\"noopener\">ViviaMeals</a>")
        .arg(cls.isEmpty() ? QString() : QStringLiteral(" class=\"%1\"").arg(cls), QString::fromLatin1(kProductUrl));
}

const char *kCss = R"CSS(/* ViviaMeals – Website (erzeugt) */
:root { --blau:#1474BC; --orange:#E0620D; --gruen:#2e9e6b; --text:#222; --grau:#6b6b6b; --linie:#dde3ea; --hell:#f4f7fa; }
* { box-sizing:border-box; }
body { margin:0; font-family:system-ui,-apple-system,"Segoe UI",Roboto,"Helvetica Neue",Arial,sans-serif; color:var(--text); background:#fff; line-height:1.5; }
a { color:var(--blau); text-decoration:none; } a:hover { text-decoration:underline; }
header.top { background:linear-gradient(180deg,#1A82CC,#0F67AB); color:#fff; padding:14px 20px; display:flex; flex-wrap:wrap; align-items:center; gap:16px; }
header.top a.brand { color:#fff; display:flex; align-items:center; gap:12px; font-size:1.45rem; font-weight:700; }
header.top a.brand img { width:44px; height:44px; }
header.top .sub { font-size:.9rem; opacity:.85; font-weight:400; display:block; }
header.top form { margin-left:auto; display:flex; gap:6px; }
header.top input[type=search] { padding:8px 10px; border-radius:6px; border:0; min-width:220px; font-size:1rem; }
header.top nav.legal { display:flex; gap:14px; font-size:.95rem; }
header.top nav.legal a { color:#fff; font-weight:600; text-decoration:none; border-bottom:1px solid rgba(255,255,255,.45); padding-bottom:1px; }
header.top nav.legal a:hover, header.top nav.legal a.active { border-bottom-color:#fff; text-decoration:none; }
footer a { color:var(--grau); }
main.legal-page { max-width:760px; } main.legal-page h2 { font-size:1.15rem; } main.legal-page address { font-style:normal; }
header.top button { padding:8px 14px; border:0; border-radius:6px; background:var(--orange); color:#fff; font-weight:600; cursor:pointer; }
.layout { display:flex; max-width:1200px; margin:0 auto; }
nav.themes { width:230px; flex:none; padding:18px 14px; border-right:1px solid var(--linie); }
nav.themes .credit { text-align:center; margin:0 0 18px; padding-bottom:14px; border-bottom:1px solid var(--linie); }
nav.themes .credit img { display:block; width:100%; max-width:210px; height:auto; margin:0 auto 8px; border-radius:10px; }
nav.themes .credit p { margin:2px 0; font-size:.88rem; color:var(--grau); }
nav.themes .credit .made { color:var(--text); font-weight:600; }
nav.themes .credit .made a, footer a.product { color:var(--blau); }
nav.themes h2 { font-size:.85rem; text-transform:uppercase; letter-spacing:.05em; color:var(--grau); margin:0 0 8px; }
nav.themes ul { list-style:none; margin:0; padding:0; }
nav.themes li a { display:flex; justify-content:space-between; padding:5px 8px; border-radius:6px; color:var(--text); }
nav.themes li a:hover, nav.themes li a.active { background:var(--hell); color:var(--blau); text-decoration:none; }
nav.themes .count { color:var(--grau); font-size:.85rem; }
nav.themes li.all-themes a { color:var(--blau); font-weight:600; }
ul.theme-index { list-style:none; padding:0; columns:3 200px; column-gap:24px; }
ul.theme-index li a { display:flex; justify-content:space-between; padding:3px 6px; border-radius:6px; color:var(--text); break-inside:avoid; }
ul.theme-index li a:hover { background:var(--hell); color:var(--blau); text-decoration:none; }
ul.theme-index .count { color:var(--grau); font-size:.85rem; }
main { flex:1; padding:18px 24px 40px; min-width:0; }
h1 { color:var(--blau); margin:.2em 0 .3em; line-height:1.2; }
h2 { color:var(--blau); border-bottom:2px solid var(--linie); padding-bottom:4px; margin-top:1.6em; }
.grid { display:grid; grid-template-columns:repeat(auto-fill,minmax(210px,1fr)); gap:16px; }
.card { border:1px solid var(--linie); border-radius:10px; overflow:hidden; background:#fff; display:flex; flex-direction:column; transition:box-shadow .15s; }
.card:hover { box-shadow:0 4px 14px rgba(0,0,0,.08); }
.card .thumb { aspect-ratio:4/3; background:var(--hell) center/cover no-repeat; display:flex; align-items:center; justify-content:center; color:#b7c4d2; font-size:2.4rem; }
.card .body { padding:10px 12px 12px; }
.card .title { font-weight:600; color:var(--text); }
.card .kcal { color:var(--orange); font-weight:600; font-size:.92rem; }
.tags { display:flex; flex-wrap:wrap; gap:4px; margin:6px 0; }
.tag { background:var(--blau); color:#fff; border-radius:4px; padding:1px 7px; font-size:.78rem; }
.tag.veg { background:var(--gruen); }
.recipe-head { display:flex; gap:24px; align-items:flex-start; flex-wrap:wrap-reverse; }
.recipe-head .info { flex:1; min-width:240px; }
.recipe-head img { width:min(360px,100%); border-radius:10px; }
.big-kcal { color:var(--orange); font-size:1.7rem; font-weight:700; }
.muted, .small, .note { color:var(--grau); } .small { font-size:.85rem; }
table.ingredients { border-collapse:collapse; }
table.ingredients td { padding:3px 8px; vertical-align:top; }
table.ingredients td.amount { text-align:right; font-weight:600; white-space:nowrap; }
table.ingredients tr.group td { padding-top:12px; font-weight:700; color:var(--blau); }
table.nutrition { border-collapse:collapse; min-width:min(520px,100%); }
table.nutrition th, table.nutrition td { border:1px solid var(--linie); padding:5px 10px; text-align:right; }
table.nutrition th:first-child, table.nutrition td:first-child { text-align:left; }
table.nutrition thead th { background:var(--hell); }
table.nutrition .sub { padding-left:1.2em; display:inline-block; }
hr.donate-rule { border:0; border-top:2px solid var(--linie); margin:2.2em 0 1.2em; }
.donate { display:flex; flex-wrap:wrap; align-items:center; gap:14px 20px; }
.donate p { margin:0; flex:1; min-width:240px; }
a.paypal { display:inline-flex; align-items:center; gap:8px; background:#FFC439; color:#111; font-weight:700; border-radius:22px;
  padding:9px 22px; white-space:nowrap; box-shadow:0 1px 3px rgba(0,0,0,.15); }
a.paypal:hover { background:#F2BA36; text-decoration:none; }
a.paypal:focus-visible { outline:3px solid var(--blau); outline-offset:2px; }
a.paypal .pp { font-style:italic; font-weight:800; } a.paypal .pp b { color:#003087; } a.paypal .pp i { color:#0070E0; font-style:inherit; }
footer { border-top:1px solid var(--linie); color:var(--grau); font-size:.85rem; padding:14px 20px; text-align:center; }
.hidden { display:none !important; }
@media (max-width:760px) { .layout { flex-direction:column; } nav.themes { width:auto; border-right:0; border-bottom:1px solid var(--linie); }
  nav.themes ul { display:flex; flex-wrap:wrap; gap:4px; }
  header.top nav.legal { width:100%; justify-content:flex-end; }
  nav.themes .credit { display:flex; align-items:center; gap:12px; text-align:left; } nav.themes .credit img { width:72px; margin:0; } header.top form { margin-left:0; width:100%; } header.top input[type=search] { flex:1; min-width:0; } }
@media print { header.top form, nav.themes, footer, hr.donate-rule, .donate { display:none; } .layout { display:block; } }
)CSS";

const char *kJs = R"JS(// ViviaMeals – Sofortsuche ohne Server (erzeugt). Ohne JavaScript übernimmt suche.php.
(function () {
  var form = document.getElementById('vm-search'); if (!form) return;
  var input = form.querySelector('input[type=search]');
  var root = form.getAttribute('data-root') || '';
  var grid = document.getElementById('vm-grid');
  if (!grid) {   // Rezeptseite: lokal (ohne PHP) zur Sofortsuche der Startseite springen
    form.addEventListener('submit', function (e) { if (location.protocol === 'file:') { e.preventDefault();
      location.href = root + 'index.html?q=' + encodeURIComponent(input.value); } });
    return;
  }
  var cards = Array.prototype.slice.call(grid.querySelectorAll('.card'));
  var info = document.getElementById('vm-info');
  function norm(s) { return (s || '').toLowerCase(); }
  function filter() {
    var words = norm(input.value).split(/\s+/).filter(Boolean), shown = 0;
    cards.forEach(function (c) {
      var hay = norm(c.getAttribute('data-search'));
      var ok = words.every(function (w) { return hay.indexOf(w) >= 0; });
      c.classList.toggle('hidden', !ok); if (ok) shown++;
    });
    if (info) info.textContent = words.length ? shown + ' Rezept' + (shown === 1 ? '' : 'e') + ' gefunden' : '';
  }
  input.addEventListener('input', filter);
  form.addEventListener('submit', function (e) { e.preventDefault(); filter(); });
  var q = new URLSearchParams(location.search).get('q'); if (q) { input.value = q; filter(); }
})();
)JS";

const char *kPhp = R"PHP(<?php
// ViviaMeals – Suche auf dem Server (erzeugt). Benötigt PHP 7.4 oder neuer.
declare(strict_types=1);
header('Content-Type: text/html; charset=utf-8');
$q = trim((string)($_GET['q'] ?? ''));
$data = json_decode((string)@file_get_contents(__DIR__ . '/daten/rezepte.json'), true);
$site = $data['site'] ?? ['title' => 'Rezepte', 'subtitle' => '', 'themes' => []];
$recipes = $data['recipes'] ?? [];
function h(string $s): string { return htmlspecialchars($s, ENT_QUOTES, 'UTF-8'); }
function low(string $s): string { return function_exists('mb_strtolower') ? mb_strtolower($s, 'UTF-8') : strtolower($s); }
$words = array_values(array_filter(preg_split('/\s+/u', low($q)) ?: []));
$hits = [];
foreach ($recipes as $r) {
    $hay = low($r['title'] . ' ' . implode(' ', $r['tags']) . ' ' . implode(' ', $r['ingredients']));
    $ok = true;
    foreach ($words as $w) { if (strpos($hay, $w) === false) { $ok = false; break; } }
    if ($ok && $words) $hits[] = $r;
}
?><!DOCTYPE html>
<html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex, follow"><link rel="icon" href="assets/logo.svg" type="image/svg+xml">
<title>Suche: <?= h($q) ?> – <?= h($site['title']) ?></title><link rel="stylesheet" href="assets/style.css"></head>
<body><header class="top"><a class="brand" href="index.html"><img src="assets/logo.svg" alt=""><span><?= h($site['title']) ?>
<span class="sub"><?= h($site['subtitle']) ?></span></span></a>
<form action="suche.php" method="get" role="search"><input type="search" name="q" value="<?= h($q) ?>" placeholder="Rezept, Zutat oder Thema …"><button>Suchen</button></form>
<?php if (!empty($site['legal'])): ?><nav class="legal" aria-label="Rechtliches"><a href="impressum.html">Impressum</a><a href="datenschutz.html">Datenschutz</a></nav><?php endif; ?></header>
<div class="layout"><nav class="themes"><div class="credit"><img src="assets/viviameals-koch.jpg" alt="ViviaMeals" width="210"><div><p class="made">Erstellt mit <a href="https://portfolio.mbergmann-sh.de/article/viviameals-rezeptverwaltung-fuer-windows-download" target="_blank" rel="noopener">ViviaMeals</a></p><p><a href="https://portfolio.mbergmann-sh.de" target="_blank" rel="noopener">portfolio.mbergmann-sh.de</a></p></div></div><h2>Themen</h2><ul>
<?php foreach ($site['themes'] as $t): ?><li><a href="<?= h($t['url']) ?>"><span><?= h($t['label']) ?></span><span class="count"><?= (int)$t['count'] ?></span></a></li><?php endforeach; ?>
</ul></nav><main><h1>Suche</h1>
<p class="muted"><?= $words ? count($hits) . ' Rezept' . (count($hits) === 1 ? '' : 'e') . ' für „' . h($q) . '“' : 'Bitte einen Suchbegriff eingeben.' ?></p>
<div class="grid"><?php foreach ($hits as $r): ?><a class="card" href="<?= h($r['url']) ?>">
<div class="thumb"<?= $r['image'] ? ' style="background-image:url(\'' . h($r['image']) . '\')"' : '' ?>><?= $r['image'] ? '' : '🍽' ?></div>
<div class="body"><div class="title"><?= h($r['title']) ?></div><?php if ($r['kcal'] > 0): ?><div class="kcal"><?= (int)$r['kcal'] ?> kcal je Portion</div><?php endif; ?></div></a>
<?php endforeach; ?></div></main></div><footer>Erstellt mit <a class="product" href="https://portfolio.mbergmann-sh.de/article/viviameals-rezeptverwaltung-fuer-windows-download" target="_blank" rel="noopener">ViviaMeals</a><?php if (!empty($site['legal'])): ?> · <a href="impressum.html">Impressum</a> · <a href="datenschutz.html">Datenschutz</a><?php endif; ?></footer></body></html>
)PHP";

const char *kLogo = R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><rect x="8" y="8" width="240" height="240" rx="48" fill="#fff" fill-opacity=".14"/><circle cx="128" cy="140" r="78" fill="#fff"/><circle cx="128" cy="140" r="56" fill="none" stroke="#1474BC" stroke-width="8"/><path d="M128 72c26-30 62-30 74-26-2 30-26 56-60 58" fill="#E0620D"/><path d="M60 196l136-108" stroke="#0F67AB" stroke-width="0"/></svg>)SVG";

struct Item {
    QString id, title, slug, file, image;
    QStringList tags, ingredients;
    double kcal = 0;
    QString body;   // Inhalt der Rezeptseite, bis die Navigation feststeht
    QString description, jsonLd;   // SEO: Kurzbeschreibung, schema.org/Recipe
    QDate lastmod;
};

// Kopfangaben einer Seite für Suchmaschinen und Vorschauen in sozialen Netzen
struct PageMeta {
    QString path;          // relativ zur Website, "" = Startseite
    QString description;
    QString image;         // relativ zur Website (bilder/x.jpg) oder leer
    QString ogType = QStringLiteral("website");
    QString jsonLd;        // fertiges JSON (ohne <script>)
    bool noindex = false;
};

// Text für ein HTML-Attribut: Zeilenumbrüche und doppelte Leerzeichen zusammenfassen
QString attr(const QString &s) { return esc(s.simplified()); }

// höchstens n Zeichen, an einer Wortgrenze gekürzt, mit „…“
QString shorten(const QString &text, int n)
{
    const QString t = text.simplified();
    if (t.size() <= n) return t;
    int cut = t.lastIndexOf(QLatin1Char(' '), n - 1);
    if (cut < n / 2) cut = n - 1;
    QString r = t.left(cut);
    while (!r.isEmpty() && QStringLiteral(",;:.-–(").contains(r.back())) r.chop(1);
    return r + QStringLiteral(" …");
}

// JSON in <script> einbetten: „</“ darf nicht vorkommen
QString scriptJson(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)).replace(QStringLiteral("</"), QStringLiteral("<\\/"));
}

// Ab so vielen Themen zeigen Rezept- und Themenseiten nur eine kurze Themenliste (eigene Themen und
// „Alle Themen …“); die volle Liste steht auf der Startseite und auf themen.html. Sonst trägt jede
// Seite die ganze Liste – bei 600 Themen und 4000 Rezepten fast 300 MB.
const int kFullNavThemes = 60;

QString shell(const Options &opt, const QString &root, const QString &title, const QString &nav, const QString &body,
              const PageMeta &meta = PageMeta())
{
    const QString base = normalizedSiteUrl(opt.siteUrl);
    const QString fullTitle = title == opt.title ? title : title + QStringLiteral(" – ") + opt.title;
    QString h;
    h += QStringLiteral("<!DOCTYPE html>\n<html lang=\"de\"><head><meta charset=\"utf-8\">"
                        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
                        "<meta name=\"generator\" content=\"ViviaMeals\">");
    h += QStringLiteral("<title>%1</title>").arg(esc(fullTitle));
    if (!meta.description.isEmpty()) h += QStringLiteral("<meta name=\"description\" content=\"%1\">").arg(attr(meta.description));
    if (meta.noindex) h += QStringLiteral("<meta name=\"robots\" content=\"noindex, follow\">");
    if (!base.isEmpty() && !meta.noindex) h += QStringLiteral("<link rel=\"canonical\" href=\"%1\">").arg(esc(base + meta.path));
    // Vorschau beim Teilen (Open Graph, auch von Messengern genutzt) – Bilder brauchen eine absolute Adresse
    h += QStringLiteral("<meta property=\"og:type\" content=\"%1\"><meta property=\"og:title\" content=\"%2\">"
                        "<meta property=\"og:site_name\" content=\"%3\"><meta property=\"og:locale\" content=\"de_DE\">")
             .arg(meta.ogType, attr(title), attr(opt.title));
    if (!meta.description.isEmpty()) h += QStringLiteral("<meta property=\"og:description\" content=\"%1\">").arg(attr(meta.description));
    if (!base.isEmpty()) h += QStringLiteral("<meta property=\"og:url\" content=\"%1\">").arg(esc(base + meta.path));
    const bool bigImage = !base.isEmpty() && !meta.image.isEmpty();
    if (bigImage) h += QStringLiteral("<meta property=\"og:image\" content=\"%1\">").arg(esc(base + meta.image));
    h += QStringLiteral("<meta name=\"twitter:card\" content=\"%1\">").arg(bigImage ? QStringLiteral("summary_large_image") : QStringLiteral("summary"));
    h += QStringLiteral("<link rel=\"icon\" href=\"%1assets/logo.svg\" type=\"image/svg+xml\">").arg(root);
    if (!meta.jsonLd.isEmpty()) h += QStringLiteral("<script type=\"application/ld+json\">%1</script>").arg(meta.jsonLd);
    h += QStringLiteral("<link rel=\"stylesheet\" href=\"%1assets/style.css\"></head><body>\n").arg(root);
    h += QStringLiteral("<header class=\"top\"><a class=\"brand\" href=\"%1index.html\"><img src=\"%1assets/logo.svg\" alt=\"\"><span>%2"
                        "<span class=\"sub\">%3</span></span></a>")
             .arg(root, esc(opt.title), esc(opt.subtitle));
    h += QStringLiteral("<form id=\"vm-search\" data-root=\"%1\" action=\"%1suche.php\" method=\"get\" role=\"search\">"
                        "<input type=\"search\" name=\"q\" placeholder=\"%2\" aria-label=\"%3\"><button>%3</button></form></header>\n")
             .arg(root, tr("Rezept, Zutat oder Thema …"), tr("Suchen"));
    if (opt.legal.enabled) {
        h.chop(QStringLiteral("</header>\n").size());
        h += QStringLiteral("<nav class=\"legal\" aria-label=\"%1\"><a href=\"%2impressum.html\"%3>%4</a><a href=\"%2datenschutz.html\"%5>%6</a></nav></header>\n")
                 .arg(tr("Rechtliches"), root, title == tr("Impressum") ? QStringLiteral(" class=\"active\"") : QString(), tr("Impressum"),
                      title == tr("Datenschutz") ? QStringLiteral(" class=\"active\"") : QString(), tr("Datenschutz"));
    }
    const bool legalPage = opt.legal.enabled && (title == tr("Impressum") || title == tr("Datenschutz"));
    h += QStringLiteral("<div class=\"layout\">%1<main%3>%2</main></div>\n").arg(nav, body, legalPage ? QStringLiteral(" class=\"legal-page\"") : QString());
    h += QStringLiteral("<footer>%1%3</footer><script src=\"%2assets/suche.js\"></script></body></html>\n")
             .arg(tr("Erstellt mit %1 am %2").arg(productLink(QStringLiteral("product")), QDate::currentDate().toString(QStringLiteral("dd.MM.yyyy")))
                      + (opt.author.isEmpty() ? QString() : QStringLiteral(" · ") + esc(opt.author)),
                  root,
                  opt.legal.enabled ? QStringLiteral(" · <a href=\"%1impressum.html\">%2</a> · <a href=\"%1datenschutz.html\">%3</a>")
                                          .arg(root, tr("Impressum"), tr("Datenschutz"))
                                    : QString());
    return h;
}

QString card(const Item &it, const QString &root)
{
    QString tags;
    for (const QString &t : it.tags.mid(0, 4))
        tags += QStringLiteral("<span class=\"tag%1\">%2</span>")
                    .arg(t == QLatin1String("vegan") || t == QLatin1String("vegetarisch") ? QStringLiteral(" veg") : QString(),
                         esc(RecipeHtml::tagLabel(t)));
    const QString search = (it.title + QLatin1Char(' ') + it.tags.join(QLatin1Char(' ')) + QLatin1Char(' ') + it.ingredients.join(QLatin1Char(' '))).toLower();
    return QStringLiteral("<a class=\"card\" href=\"%1%2\" data-search=\"%3\"><div class=\"thumb\"%4>%5</div>"
                          "<div class=\"body\"><div class=\"title\">%6</div>%7<div class=\"tags\">%8</div></div></a>\n")
        .arg(root, it.file, esc(search),
             it.image.isEmpty() ? QString() : QStringLiteral(" style=\"background-image:url('%1%2')\"").arg(root, it.image),
             it.image.isEmpty() ? QStringLiteral("🍽") : QString(), esc(it.title),
             it.kcal > 0 ? QStringLiteral("<div class=\"kcal\">%1</div>").arg(tr("%1 kcal je Portion").arg(qRound(it.kcal))) : QString(), tags);
}

} // namespace

QString slug(const QString &text)
{
    QString s = text.toLower();
    s.replace(QStringLiteral("ä"), QStringLiteral("ae"));
    s.replace(QStringLiteral("ö"), QStringLiteral("oe"));
    s.replace(QStringLiteral("ü"), QStringLiteral("ue"));
    s.replace(QStringLiteral("ß"), QStringLiteral("ss"));
    s = s.normalized(QString::NormalizationForm_D);
    static const QRegularExpression kRe216_0(QStringLiteral("[\\x{0300}-\\x{036f}]"));
    s.remove(kRe216_0);
    static const QRegularExpression kRe217_0(QStringLiteral("[^a-z0-9]+"));
    s.replace(kRe217_0, QStringLiteral("-"));
    static const QRegularExpression kRe218_0(QStringLiteral("^-+|-+$"));
    s.remove(kRe218_0);
    if (s.size() > 60) s = s.left(60);
    return s.isEmpty() ? QStringLiteral("rezept") : s;
}

QStringList Legal::missing() const
{
    QStringList m;
    if (name.trimmed().isEmpty()) m << QCoreApplication::translate("WebsiteExport", "Name");
    if (street.trimmed().isEmpty()) m << QCoreApplication::translate("WebsiteExport", "Straße und Hausnummer");
    if (zipCity.trimmed().isEmpty()) m << QCoreApplication::translate("WebsiteExport", "PLZ und Ort");
    if (!email.contains(QLatin1Char('@'))) m << QCoreApplication::translate("WebsiteExport", "E-Mail-Adresse");
    return m;
}

QString obfuscatedMail(const QString &email)
{
    QString out;
    // Zahl ausdrücklich als int: unter Qt 6 fügt arg(char16_t) sonst das Zeichen selbst ein („&#m;“)
    for (const QChar c : email.trimmed()) out += QStringLiteral("&#%1;").arg(int(c.unicode()));
    return out;
}

namespace {

QString addressHtml(const Legal &l)
{
    QStringList lines{ esc(l.name.trimmed()), esc(l.street.trimmed()), esc(l.zipCity.trimmed()) };
    if (!l.country.trimmed().isEmpty()) lines << esc(l.country.trimmed());
    lines.removeAll(QString());
    return QStringLiteral("<address>%1</address>").arg(lines.join(QStringLiteral("<br>")));
}

QString contactHtml(const Legal &l)
{
    QStringList c;
    if (!l.email.trimmed().isEmpty()) {
        const QString m = obfuscatedMail(l.email);
        c << QStringLiteral("E-Mail: <a href=\"&#109;&#97;&#105;&#108;&#116;&#111;&#58;%1\">%1</a>").arg(m);
    }
    if (!l.phone.trimmed().isEmpty()) c << QStringLiteral("Telefon: %1").arg(esc(l.phone.trimmed()));
    return c.isEmpty() ? QString() : QStringLiteral("<p>%1</p>").arg(c.join(QStringLiteral("<br>")));
}

QString monthYear()
{
    static const char *months[] = { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember" };
    const QDate d = QDate::currentDate();
    return QStringLiteral("%1 %2").arg(QString::fromUtf8(months[d.month() - 1])).arg(d.year());
}

} // namespace

QString normalizedSiteUrl(const QString &url)
{
    QString u = url.trimmed();
    if (u.isEmpty()) return {};
    if (!u.contains(QStringLiteral("://"))) u.prepend(QStringLiteral("https://"));
    QUrl q(u, QUrl::StrictMode);
    if (!q.isValid() || (q.scheme() != QLatin1String("https") && q.scheme() != QLatin1String("http"))) return {};
    if (!q.host().contains(QLatin1Char('.')) || !q.userInfo().isEmpty()) return {};
    q.setQuery(QString());
    q.setFragment(QString());
    q.setHost(q.host().toLower());
    QString path = q.path();
    if (path.endsWith(QLatin1String("/index.html")) || path.endsWith(QLatin1String("/index.php")))
        path = path.left(path.lastIndexOf(QLatin1Char('/')) + 1);
    if (!path.endsWith(QLatin1Char('/'))) path += QLatin1Char('/');
    q.setPath(path);
    return q.toString(QUrl::FullyEncoded);
}

QString recipeDescription(const Recipe &r)
{
    QStringList parts;
    if (r.servings > 0) parts << r.servingsText();
    if (r.prepMinutes > 0) parts << tr("%1 Minuten").arg(r.prepMinutes);
    if (r.nutrition.valid() && r.nutrition.perServing.kcal > 0)
        parts << tr("%1 kcal je %2").arg(qRound(r.nutrition.perServing.kcal))
                     .arg(r.yieldUnit.isEmpty() ? tr("Portion") : r.yieldUnit);
    QString d = tr("Rezept für %1").arg(r.title.simplified());
    if (!parts.isEmpty()) d += QStringLiteral(" (") + parts.join(QStringLiteral(", ")) + QLatin1Char(')');
    QStringList names;
    for (const Ingredient &i : r.ingredients)
        if (!i.heading && !i.name.trimmed().isEmpty() && !names.contains(i.name.simplified(), Qt::CaseInsensitive)) names << i.name.simplified();
    if (!names.isEmpty()) {
        const QString last = names.size() > 1 ? names.takeLast() : QString();
        d += tr(" mit %1").arg(names.join(QStringLiteral(", ")) + (last.isEmpty() ? QString() : tr(" und %1").arg(last)));
    }
    d += QLatin1Char('.');
    return shorten(d, 155);
}

QString recipeJsonLd(const Recipe &r, const Options &opt, const QString &imageUrl, const QString &pageUrl)
{
    QJsonObject o{ { QStringLiteral("@context"), QStringLiteral("https://schema.org") },
                   { QStringLiteral("@type"), QStringLiteral("Recipe") },
                   { QStringLiteral("name"), r.title.simplified() },
                   { QStringLiteral("description"), recipeDescription(r) },
                   { QStringLiteral("inLanguage"), r.language.isEmpty() ? QStringLiteral("de") : r.language } };
    if (!pageUrl.isEmpty()) o.insert(QStringLiteral("url"), pageUrl);
    if (!imageUrl.isEmpty()) o.insert(QStringLiteral("image"), QJsonArray{ imageUrl });
    const QString author = opt.author.trimmed().isEmpty() ? opt.legal.name.trimmed() : opt.author.trimmed();
    if (!author.isEmpty()) o.insert(QStringLiteral("author"), QJsonObject{ { QStringLiteral("@type"), QStringLiteral("Person") }, { QStringLiteral("name"), author } });
    const QDateTime when = r.created.isValid() ? r.created : r.modified;
    if (when.isValid()) o.insert(QStringLiteral("datePublished"), when.date().toString(Qt::ISODate));
    if (r.modified.isValid()) o.insert(QStringLiteral("dateModified"), r.modified.date().toString(Qt::ISODate));
    if (r.servings > 0) o.insert(QStringLiteral("recipeYield"), r.servingsText());
    if (r.prepMinutes > 0) o.insert(QStringLiteral("totalTime"), QStringLiteral("PT%1M").arg(r.prepMinutes));
    QJsonArray ing;
    for (const Ingredient &i : r.ingredients)
        if (!i.heading && !i.name.trimmed().isEmpty()) ing.append(i.displayLine().simplified());
    if (!ing.isEmpty()) o.insert(QStringLiteral("recipeIngredient"), ing);
    QJsonArray steps;
    for (const Markup::Block &b : Markup::parse(r.instructions)) {
        QString t;
        for (const Markup::Run &run : b.runs) t += run.text;
        t = t.simplified();
        if (!t.isEmpty()) steps.append(QJsonObject{ { QStringLiteral("@type"), QStringLiteral("HowToStep") }, { QStringLiteral("text"), t } });
    }
    if (!steps.isEmpty()) o.insert(QStringLiteral("recipeInstructions"), steps);
    QStringList labels;
    for (const QString &t : r.tags) labels << RecipeHtml::tagLabel(t);
    if (!labels.isEmpty()) {
        o.insert(QStringLiteral("keywords"), labels.join(QStringLiteral(", ")));
        o.insert(QStringLiteral("recipeCategory"), labels.first());
    }
    QJsonArray diet;
    if (r.hasTag(QStringLiteral("vegan"))) diet.append(QStringLiteral("https://schema.org/VeganDiet"));
    if (r.hasTag(QStringLiteral("vegetarisch")) || r.hasTag(QStringLiteral("vegan"))) diet.append(QStringLiteral("https://schema.org/VegetarianDiet"));
    if (!diet.isEmpty()) o.insert(QStringLiteral("suitableForDiet"), diet);
    if (r.nutrition.valid() && r.nutrition.perServing.kcal > 0) {
        const Nutrients &n = r.nutrition.perServing;
        auto g = [](double v) { return QString::number(v, 'f', v < 10 ? 1 : 0) + QStringLiteral(" g"); };
        o.insert(QStringLiteral("nutrition"), QJsonObject{
            { QStringLiteral("@type"), QStringLiteral("NutritionInformation") },
            { QStringLiteral("servingSize"), r.yieldUnit.isEmpty() ? tr("1 Portion") : QStringLiteral("1 ") + r.yieldUnit },
            { QStringLiteral("calories"), QStringLiteral("%1 kcal").arg(qRound(n.kcal)) },
            { QStringLiteral("fatContent"), g(n.fat) },
            { QStringLiteral("saturatedFatContent"), g(n.satFat) },
            { QStringLiteral("carbohydrateContent"), g(n.carbs) },
            { QStringLiteral("sugarContent"), g(n.sugar) },
            { QStringLiteral("fiberContent"), g(n.fiber) },
            { QStringLiteral("proteinContent"), g(n.protein) },
            { QStringLiteral("sodiumContent"), QString::number(n.salt * 400.0, 'f', 0) + QStringLiteral(" mg") } });
    }
    return scriptJson(o);
}

QString sitemapXml(const QString &baseUrl, const QList<SitemapEntry> &entries)
{
    QString x = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                               "<urlset xmlns=\"http://www.sitemaps.org/schemas/sitemap/0.9\">\n");
    for (const SitemapEntry &e : entries) {
        x += QStringLiteral("  <url><loc>%1</loc>").arg(esc(baseUrl + e.path));
        if (e.lastmod.isValid()) x += QStringLiteral("<lastmod>%1</lastmod>").arg(e.lastmod.toString(Qt::ISODate));
        x += QStringLiteral("</url>\n");
    }
    x += QStringLiteral("</urlset>\n");
    return x;
}

QString robotsTxt(const QString &baseUrl)
{
    const QString path = baseUrl.isEmpty() ? QStringLiteral("/") : QUrl(baseUrl).path();
    QString t = QStringLiteral("# ViviaMeals – Hinweise für Suchmaschinen (erzeugt)\n"
                               "User-agent: *\nDisallow: %1suche.php\n").arg(path);
    if (!baseUrl.isEmpty()) t += QStringLiteral("\nSitemap: %1sitemap.xml\n").arg(baseUrl);
    return t;
}

QString defaultDonationText()
{
    return tr("Wenn Ihnen diese Seite und meine Rezepte gefallen, dann freue ich mich über einen kleinen Obolus "
              "für meine Gewürzekasse - besten Dank!");
}

QString normalizedPayPalUrl(const QString &url)
{
    QString u = url.trimmed();
    if (u.isEmpty()) return {};
    if (!u.contains(QStringLiteral("://"))) u.prepend(QStringLiteral("https://"));
    QUrl q(u, QUrl::StrictMode);
    if (!q.isValid() || (q.scheme() != QLatin1String("https") && q.scheme() != QLatin1String("http"))) return {};
    const QString host = q.host().toLower();
    const bool me = host == QLatin1String("paypal.me") || host == QLatin1String("www.paypal.me");
    const bool com = host == QLatin1String("paypal.com") || host.endsWith(QLatin1String(".paypal.com"));
    if (!me && !com) return {};
    if (me) {
        // PayPal.me braucht einen Namen hinter dem Schrägstrich
        if (q.path().size() < 2) return {};
        q.setHost(QStringLiteral("www.paypal.me"));
    }
    q.setScheme(QStringLiteral("https"));
    return q.toString(QUrl::FullyEncoded);
}

QString donationHtml(const Options &opt)
{
    if (!opt.donation.enabled) return {};
    const QString url = normalizedPayPalUrl(opt.donation.url);
    if (url.isEmpty()) return {};
    const QString text = opt.donation.text.trimmed().isEmpty() ? defaultDonationText() : opt.donation.text.trimmed();
    return QStringLiteral("<hr class=\"donate-rule\"><div class=\"donate\"><p>%1</p>"
                          "<a class=\"paypal\" href=\"%2\" target=\"_blank\" rel=\"noopener noreferrer\" title=\"%3\">"
                          "<span>%4</span> <span class=\"pp\"><b>Pay</b><i>Pal</i></span></a></div>")
        .arg(esc(text), esc(url), tr("Öffnet PayPal in einem neuen Fenster"), tr("Spenden mit"));
}

QString impressumBody(const Options &opt)
{
    const Legal &l = opt.legal;
    QString h = QStringLiteral("<h1>Impressum</h1>");
    h += QStringLiteral("<h2>Angaben gemäß § 5 DDG</h2>") + addressHtml(l);
    const QString contact = contactHtml(l);
    if (!contact.isEmpty()) h += QStringLiteral("<h2>Kontakt</h2>") + contact;
    h += QStringLiteral("<h2>Verantwortlich für den Inhalt nach § 18 Abs. 2 MStV</h2>");
    if (l.responsible.trimmed().isEmpty())
        h += addressHtml(Legal{ true, l.name, l.street, l.zipCity, QString(), QString(), QString(), QString(), QString() });
    else
        h += QStringLiteral("<p>%1</p>").arg(esc(l.responsible.trimmed()).replace(QLatin1Char('\n'), QStringLiteral("<br>")));
    h += QStringLiteral(
        "<h2>Haftung für Inhalte</h2>"
        "<p>Die Rezepte und Texte dieser Website wurden mit Sorgfalt zusammengestellt. Für Richtigkeit, Vollständigkeit und "
        "Aktualität wird jedoch keine Gewähr übernommen. Das gilt besonders für die Nährwertangaben: Sie werden aus den "
        "Zutaten berechnet, sind Schätzwerte und ersetzen keine ärztliche oder Ernährungsberatung.</p>"
        "<h2>Haftung für Links</h2>"
        "<p>Diese Website enthält Links zu Websites Dritter. Für deren Inhalte sind allein deren Betreiber verantwortlich. "
        "Zum Zeitpunkt der Verlinkung waren keine Rechtsverstöße erkennbar; werden solche bekannt, wird der Link entfernt.</p>"
        "<h2>Urheberrecht</h2>"
        "<p>Texte und Fotos dieser Website sind urheberrechtlich geschützt. Rezepte aus anderen Quellen sind beim jeweiligen "
        "Rezept mit ihrer Quelle gekennzeichnet. Eine Vervielfältigung oder Verbreitung über den privaten Gebrauch hinaus ist "
        "nur mit Zustimmung der Rechteinhaber erlaubt.</p>");
    h += QStringLiteral("<p class=\"small\">Die Website wurde mit ViviaMeals erstellt.</p>");
    return h;
}

QString datenschutzBody(const Options &opt)
{
    const Legal &l = opt.legal;
    const QString hoster = l.hoster.trimmed().isEmpty()
                               ? QStringLiteral("Die Website wird bei einem Webhosting-Anbieter betrieben.")
                               : QStringLiteral("Die Website wird bei folgendem Anbieter betrieben: %1.")
                                     .arg(esc(l.hoster.trimmed()).replace(QLatin1Char('\n'), QStringLiteral(", ")));
    QString h = QStringLiteral("<h1>Datenschutzhinweise</h1>");
    h += QStringLiteral("<h2>1. Verantwortlicher</h2>") + addressHtml(l) + contactHtml(l);
    h += QStringLiteral(
        "<h2>2. Das Wichtigste in Kürze</h2>"
        "<p>Diese Website ist eine statische Rezeptsammlung. Sie setzt <b>keine Cookies</b>, verwendet <b>keine Analyse- oder "
        "Tracking-Werkzeuge</b>, hat kein Kontaktformular und bindet <b>keine Inhalte fremder Anbieter</b> ein – keine externen "
        "Schriften, Karten, Videos oder Social-Media-Schaltflächen. Personenbezogene Daten werden nur in dem Umfang verarbeitet, "
        "der technisch für die Auslieferung der Seiten nötig ist.</p>");
    h += QStringLiteral(
        "<h2>3. Hosting und Server-Logdateien</h2>"
        "<p>%1 Beim Aufruf jeder Seite überträgt Ihr Browser technisch bedingt Daten, die der "
        "Webserver in Logdateien speichern kann: IP-Adresse, Datum und Uhrzeit, aufgerufene Seite oder Datei, übertragene "
        "Datenmenge, Statusmeldung, Browser und Betriebssystem sowie die zuvor besuchte Seite (Referrer).</p>"
        "<p>Diese Daten dienen der sicheren und stabilen Bereitstellung der Website und der Abwehr von Missbrauch; sie werden "
        "nicht mit anderen Daten zusammengeführt und nicht zur Erstellung von Profilen genutzt. Rechtsgrundlage ist "
        "Art. 6 Abs. 1 lit. f DSGVO (berechtigtes Interesse am sicheren Betrieb der Website). Der Hoster verarbeitet die Daten "
        "im Auftrag des Verantwortlichen (Art. 28 DSGVO) und löscht die Logdateien nach seinen Vorgaben, in der Regel nach "
        "wenigen Wochen.</p>").arg(hoster);
    h += QStringLiteral(
        "<h2>4. Suche</h2>"
        "<p>Die Sofortsuche läuft vollständig in Ihrem Browser; Ihre Suchbegriffe verlassen dabei Ihr Gerät nicht. Ist "
        "JavaScript abgeschaltet, übernimmt der Server die Suche (suche.php). Der Suchbegriff wird dann als Teil der "
        "Seitenadresse übertragen und kann in den Server-Logdateien erscheinen (siehe 3); gesondert gespeichert wird er nicht.</p>"
        "<h2>5. Kontakt per E-Mail</h2>"
        "<p>Wenn Sie per E-Mail Kontakt aufnehmen, werden Ihre Angaben (E-Mail-Adresse, ggf. Name und der Inhalt Ihrer "
        "Nachricht) nur zur Bearbeitung Ihrer Anfrage verwendet und gelöscht, sobald sie erledigt ist und keine gesetzlichen "
        "Aufbewahrungspflichten entgegenstehen. Rechtsgrundlage ist Art. 6 Abs. 1 lit. f DSGVO (berechtigtes Interesse an der "
        "Beantwortung von Anfragen).</p>"
        "<h2>6. Links zu anderen Websites</h2>"
        "<p>Links zu anderen Websites – etwa zu Rezeptquellen oder zu portfolio.mbergmann-sh.de – sind einfache Verweise. Erst "
        "wenn Sie einen solchen Link anklicken, werden Daten an den jeweiligen Anbieter übertragen; dort gelten dessen "
        "Datenschutzhinweise.</p>");
    int section = 7;
    if (!donationHtml(opt).isEmpty())
        h += QStringLiteral(
            "<h2>%1. Spenden über PayPal</h2>"
            "<p>Unter den Rezepten steht eine Schaltfläche „Spenden mit PayPal“. Sie ist ein einfacher Link: Beim Aufruf "
            "der Seiten werden keine Inhalte, Skripte oder Bilder von PayPal geladen. Erst wenn Sie die Schaltfläche anklicken, "
            "öffnet sich die Website von PayPal (PayPal (Europe) S.à r.l. et Cie, S.C.A., 22-24 Boulevard Royal, L-2449 "
            "Luxemburg); dort gelten deren Datenschutzhinweise.</p>"
            "<p>Wenn Sie spenden, übermittelt PayPal dem Verantwortlichen die für die Zahlung nötigen Angaben, in der Regel "
            "Ihren Namen, Ihre E-Mail-Adresse, den Betrag und gegebenenfalls Ihre Nachricht. Diese Angaben werden nur zur "
            "Abwicklung und Zuordnung der Spende verwendet (Art. 6 Abs. 1 lit. b DSGVO) und gelöscht, sobald sie dafür nicht "
            "mehr benötigt werden und keine gesetzlichen Aufbewahrungspflichten entgegenstehen (Art. 6 Abs. 1 lit. c DSGVO).</p>")
                 .arg(section++);
    h += QStringLiteral(
        "<h2>%1. Ihre Rechte</h2>"
        "<p>Sie haben das Recht auf Auskunft über die zu Ihrer Person gespeicherten Daten (Art. 15 DSGVO), auf Berichtigung "
        "(Art. 16), Löschung (Art. 17), Einschränkung der Verarbeitung (Art. 18) und Datenübertragbarkeit (Art. 20) sowie das "
        "Recht, Verarbeitungen auf Grundlage berechtigter Interessen zu widersprechen (Art. 21 DSGVO). Wenden Sie sich dazu an "
        "die oben genannte Adresse.</p>"
        "<p>Außerdem können Sie sich bei einer Datenschutz-Aufsichtsbehörde beschweren (Art. 77 DSGVO), zum Beispiel bei der "
        "Behörde Ihres Wohnorts oder der für den Verantwortlichen zuständigen Landesbehörde.</p>").arg(section);
    h += QStringLiteral("<p class=\"small\">Stand: %1</p>").arg(monthYear());
    return h;
}

bool exportSite(const QString &folder, const Options &opt, QString *error, const std::function<bool(int, int)> &progress)
{
    RecipeDb &db = RecipeDb::instance();
    QDir out(folder);
    if (!out.exists() && !QDir().mkpath(folder)) {
        if (error) *error = tr("Der Zielordner kann nicht angelegt werden.");
        return false;
    }
    for (const char *d : { "rezepte", "themen", "bilder", "assets", "daten" }) out.mkpath(QLatin1String(d));

    // Rezepte sammeln
    QList<Item> items;
    QHash<QString, int> used;
    QStringList ids;
    for (const RecipeSummary &s : db.summaries())
        if (opt.onlyIds.isEmpty() || opt.onlyIds.contains(s.id)) ids << s.id;
    // Fortschritt über alle Schritte: Rezepte laden, Rezeptseiten schreiben, Themenseiten, Rest
    int total = int(ids.size()) * 2 + 4;
    RecipeHtml::Style st;
    st.forWeb = true;
    st.imageWidth = 360;
    const QString donation = donationHtml(opt);
    int done = 0;
    for (const QString &id : ids) {
        Recipe r;
        if (!db.load(id, &r)) continue;
        Item it;
        it.id = id;
        it.title = r.title;
        QString sl = slug(r.title);
        if (used.contains(sl)) sl += QStringLiteral("-%1").arg(++used[sl]);
        else used.insert(sl, 1);
        it.slug = sl;
        it.file = QStringLiteral("rezepte/%1.html").arg(sl);
        it.tags = r.tags;
        for (const Ingredient &i : r.ingredients)
            if (!i.heading) it.ingredients << i.name;
        it.kcal = r.nutrition.valid() ? r.nutrition.perServing.kcal : 0;
        if (!r.image.isEmpty()) {
            QImage img;
            img.loadFromData(QByteArray::fromBase64(r.image.toLatin1()));
            if (!img.isNull()) {
                it.image = QStringLiteral("bilder/%1.jpg").arg(sl);
                img.save(out.filePath(it.image), "JPG", 85);
            }
        }
        // Rezeptseite
        st.imageSrc = it.image.isEmpty() ? QString() : QStringLiteral("../") + it.image;
        QString body;
        body += QStringLiteral("<div class=\"recipe-head\"><div class=\"info\"><h1>%1</h1>").arg(esc(r.title));
        body += QStringLiteral("<p><b>%1</b>").arg(esc(r.servingsText()));
        if (r.prepMinutes > 0) body += QStringLiteral(" · ") + tr("%1 Minuten").arg(r.prepMinutes);
        body += QStringLiteral("</p>");
        if (opt.nutrition && it.kcal > 0)
            body += QStringLiteral("<p><span class=\"big-kcal\">%1 kcal</span> <span class=\"muted\">%2 kJ %3</span></p>")
                        .arg(qRound(r.nutrition.perServing.kcal))
                        .arg(qRound(r.nutrition.perServing.kJ()))
                        .arg(r.yieldUnit.isEmpty() ? tr("je Portion") : tr("je %1").arg(esc(r.yieldUnit)));
        body += QStringLiteral("<div class=\"tags\">");
        for (const QString &t : r.tags)
            body += QStringLiteral("<a class=\"tag%1\" href=\"../themen/%2.html\">%3</a>")
                        .arg(t == QLatin1String("vegan") || t == QLatin1String("vegetarisch") ? QStringLiteral(" veg") : QString(), slug(t),
                             esc(RecipeHtml::tagLabel(t)));
        body += QStringLiteral("</div></div>");
        if (!it.image.isEmpty()) body += QStringLiteral("<img src=\"../%1\" alt=\"%2\">").arg(it.image, esc(r.title));
        body += QStringLiteral("</div>");
        body += QStringLiteral("<h2>%1</h2>").arg(tr("Zutaten")) + RecipeHtml::ingredientsTable(r, st);
        body += QStringLiteral("<h2>%1</h2>").arg(tr("Zubereitung"));
        if (!RecipeHtml::languageNote(r).isEmpty())
            body += QStringLiteral("<p class=\"muted\"><i>%1</i></p>").arg(esc(RecipeHtml::languageNote(r)));
        body += RecipeHtml::instructionsHtml(r);
        body += donation;   // Trennlinie, Text und PayPal-Schaltfläche direkt nach der Zubereitung (wenn eingeschaltet)
        if (opt.nutrition) body += QStringLiteral("<h2>%1</h2>").arg(tr("Nährwerte")) + RecipeHtml::nutritionTable(r, st);
        if (!r.source.isEmpty()) body += QStringLiteral("<p class=\"small\">%1 %2</p>").arg(tr("Quelle:"), esc(r.source));
        static const QRegularExpression kRe294_0(QStringLiteral("\\s+"));
        it.ingredients.replaceInStrings(kRe294_0, QStringLiteral(" "));
        // geschrieben wird erst, wenn alle Themen bekannt sind (Navigation) – bis dahin im Speicher
        it.body = body;
        // SEO: Kurzbeschreibung, Datum, schema.org/Recipe (absolute Adressen nur mit bekannter Website-Adresse)
        it.description = recipeDescription(r);
        it.lastmod = (r.modified.isValid() ? r.modified : r.created).date();
        {
            const QString base = normalizedSiteUrl(opt.siteUrl);
            const QString img = it.image.isEmpty() ? QString() : (base.isEmpty() ? QStringLiteral("../") : base) + it.image;
            it.jsonLd = recipeJsonLd(r, opt, img, base.isEmpty() ? QString() : base + it.file);
        }
        items << it;
        ++done;
        if (progress && !progress(done, total)) {
            if (error) *error = tr("Abgebrochen.");
            return false;
        }
    }

    // Themen (Tags) mit Anzahl
    QMap<QString, QList<int>> themes;
    for (int i = 0; i < items.size(); ++i)
        for (const QString &t : items[i].tags) themes[t].append(i);
    total = int(ids.size()) + int(items.size()) + int(themes.size()) + 4;
    const bool compact = themes.size() > kFullNavThemes;
    auto credit = [&](const QString &root) {
        // oben in der Spalte: Bild wie im Über-Dialog, „Erstellt mit ViviaMeals“ und Link zum Autor
        return QStringLiteral("<div class=\"credit\"><img src=\"%1assets/viviameals-koch.jpg\" alt=\"ViviaMeals\" width=\"210\">"
                              "<div><p class=\"made\">%2</p><p><a href=\"https://portfolio.mbergmann-sh.de\" target=\"_blank\" rel=\"noopener\">"
                              "portfolio.mbergmann-sh.de</a></p></div></div>")
            .arg(root, tr("Erstellt mit %1").arg(productLink()));
    };
    // Listeneinträge je Thema einmal bauen (je Pfadtiefe), nicht für jede Seite neu
    auto themeLi = [&](const QString &root, const QString &key, bool active) {
        return QStringLiteral("<li><a href=\"%1themen/%2.html\"%3><span>%4</span><span class=\"count\">%5</span></a></li>")
            .arg(root, slug(key), active ? QStringLiteral(" class=\"active\"") : QString(), esc(RecipeHtml::tagLabel(key)))
            .arg(themes.value(key).size());
    };
    QHash<QString, QStringList> liCache;   // Pfadtiefe → Einträge in Themenreihenfolge
    QHash<QString, int> themeIndex;
    {
        int n = 0;
        for (auto it = themes.constBegin(); it != themes.constEnd(); ++it) themeIndex.insert(it.key(), n++);
    }
    auto allLi = [&](const QString &root) -> const QStringList & {
        auto it = liCache.find(root);
        if (it == liCache.end()) {
            QStringList l;
            for (auto t = themes.constBegin(); t != themes.constEnd(); ++t) l << themeLi(root, t.key(), false);
            it = liCache.insert(root, l);
        }
        return it.value();
    };
    // own: Themen der Seite für die kurze Liste (nur bei vielen Themen); nullptr = volle Liste
    auto nav = [&](const QString &root, const QString &active, const QStringList *own = nullptr) {
        QString n = QStringLiteral("<nav class=\"themes\">") + credit(root);
        n += QStringLiteral("<h2>%1</h2><ul>").arg(tr("Themen"));
        n += QStringLiteral("<li><a href=\"%1index.html\"%2><span>%3</span><span class=\"count\">%4</span></a></li>")
                 .arg(root, active.isEmpty() ? QStringLiteral(" class=\"active\"") : QString(), tr("Alle Rezepte"))
                 .arg(items.size());
        if (compact && own) {
            QStringList mine = *own;
            mine.removeDuplicates();
            std::sort(mine.begin(), mine.end(), [&](const QString &a, const QString &b) { return themeIndex.value(a) < themeIndex.value(b); });
            for (const QString &t : mine)
                if (themes.contains(t)) n += themeLi(root, t, t == active);
            n += QStringLiteral("<li class=\"all-themes\"><a href=\"%1themen.html\"><span>%2</span></a></li>")
                     .arg(root, tr("Alle %1 Themen …").arg(themes.size()));
        } else {
            const QStringList &l = allLi(root);
            const int a = themeIndex.value(active, -1);
            for (int i = 0; i < l.size(); ++i) n += (i == a) ? themeLi(root, active, true) : l.at(i);
        }
        n += QStringLiteral("</ul></nav>");
        return n;
    };
    auto step = [&]() {
        ++done;
        if (progress && !progress(done, total)) {
            if (error) *error = tr("Abgebrochen.");
            return false;
        }
        return true;
    };
    // Rezeptseiten schreiben (einmal, mit Rahmen und Navigation)
    for (Item &it : items) {
        PageMeta pm;
        pm.path = it.file;
        pm.description = it.description;
        pm.image = it.image;
        pm.ogType = QStringLiteral("article");
        pm.jsonLd = it.jsonLd;
        if (!writeText(out.filePath(it.file), shell(opt, QStringLiteral("../"), it.title, nav(QStringLiteral("../"), QStringLiteral("\x01"), &it.tags), it.body, pm), error))
            return false;
        it.body.clear();
        it.jsonLd.clear();
        if (!step()) return false;
    }
    // Startseite
    auto grid = [&](const QList<int> &idx, const QString &root) {
        QString g = QStringLiteral("<p id=\"vm-info\" class=\"muted\"></p><div class=\"grid\" id=\"vm-grid\">");
        for (int i : idx) g += card(items[i], root);
        g += QStringLiteral("</div>");
        return g;
    };
    QList<int> all;
    for (int i = 0; i < items.size(); ++i) all << i;
    const QString indexBody = QStringLiteral("<h1>%1</h1><p class=\"muted\">%2</p>")
                                  .arg(esc(opt.title), items.size() == 1 ? tr("1 Rezept") : tr("%1 Rezepte").arg(items.size()));
    const QStringList noThemes;
    // Impressum und Datenschutzhinweise
    if (opt.legal.enabled) {
        if (!writeText(out.filePath(QStringLiteral("impressum.html")), shell(opt, QString(), tr("Impressum"), nav(QString(), QStringLiteral("\x01"), &noThemes), impressumBody(opt), PageMeta{ QStringLiteral("impressum.html"), tr("Impressum von %1").arg(opt.title), {}, QStringLiteral("website"), {}, false }), error))
            return false;
        if (!writeText(out.filePath(QStringLiteral("datenschutz.html")), shell(opt, QString(), tr("Datenschutz"), nav(QString(), QStringLiteral("\x01"), &noThemes), datenschutzBody(opt), PageMeta{ QStringLiteral("datenschutz.html"), tr("Datenschutzhinweise von %1").arg(opt.title), {}, QStringLiteral("website"), {}, false }), error))
            return false;
    } else {
        QFile::remove(out.filePath(QStringLiteral("impressum.html")));
        QFile::remove(out.filePath(QStringLiteral("datenschutz.html")));
    }
    // Beschreibung einer Liste: Untertitel bzw. Anzahl und die ersten Rezepttitel
    auto listDescription = [&](const QString &lead, const QList<int> &idx) {
        QStringList names;
        for (int i : idx.mid(0, 8)) names << items[i].title.simplified();
        return shorten(lead + (names.isEmpty() ? QString() : QStringLiteral(": ") + names.join(QStringLiteral(", "))), 155);
    };
    const QString base = normalizedSiteUrl(opt.siteUrl);
    PageMeta indexMeta;
    indexMeta.description = listDescription(
        (opt.subtitle.trimmed().isEmpty() ? QString() : opt.subtitle.trimmed() + QStringLiteral(" – "))
            + (items.size() == 1 ? tr("1 Rezept") : tr("%1 Rezepte").arg(items.size())),
        all);
    for (int i : all)
        if (!items[i].image.isEmpty()) { indexMeta.image = items[i].image; break; }
    if (!base.isEmpty()) {
        // WebSite mit Suchfeld (Sitelinks-Suche)
        indexMeta.jsonLd = scriptJson(QJsonObject{
            { QStringLiteral("@context"), QStringLiteral("https://schema.org") },
            { QStringLiteral("@type"), QStringLiteral("WebSite") },
            { QStringLiteral("name"), opt.title },
            { QStringLiteral("url"), base },
            { QStringLiteral("inLanguage"), QStringLiteral("de") },
            { QStringLiteral("potentialAction"), QJsonObject{
                  { QStringLiteral("@type"), QStringLiteral("SearchAction") },
                  { QStringLiteral("target"), base + QStringLiteral("suche.php?q={search_term_string}") },
                  { QStringLiteral("query-input"), QStringLiteral("required name=search_term_string") } } } });
    }
    if (!writeText(out.filePath(QStringLiteral("index.html")), shell(opt, QString(), opt.title, nav(QString(), QString()), indexBody + grid(all, QString()), indexMeta), error))
        return false;
    if (!step()) return false;
    for (auto it = themes.constBegin(); it != themes.constEnd(); ++it) {
        const QString body = QStringLiteral("<h1>%1</h1><p class=\"muted\">%2</p>").arg(esc(RecipeHtml::tagLabel(it.key())),
                                                                                       it.value().size() == 1 ? tr("1 Rezept") : tr("%1 Rezepte").arg(it.value().size()))
                             + grid(it.value(), QStringLiteral("../"));
        const QStringList own{ it.key() };
        PageMeta tm;
        tm.path = QStringLiteral("themen/%1.html").arg(slug(it.key()));
        tm.description = listDescription(tr("%1 – %2 auf %3").arg(RecipeHtml::tagLabel(it.key()),
                                                                     it.value().size() == 1 ? tr("1 Rezept") : tr("%1 Rezepte").arg(it.value().size()),
                                                                     opt.title),
                                         it.value());
        for (int i : it.value())
            if (!items[i].image.isEmpty()) { tm.image = items[i].image; break; }
        if (!writeText(out.filePath(tm.path),
                       shell(opt, QStringLiteral("../"), RecipeHtml::tagLabel(it.key()), nav(QStringLiteral("../"), it.key(), &own), body, tm), error))
            return false;
        if (!step()) return false;
    }
    // Übersicht aller Themen (Ziel von „Alle Themen …“ bei vielen Themen)
    {
        QString body = QStringLiteral("<h1>%1</h1><p class=\"muted\">%2</p><ul class=\"theme-index\">")
                           .arg(tr("Alle Themen"), themes.size() == 1 ? tr("1 Thema") : tr("%1 Themen").arg(themes.size()));
        for (auto it = themes.constBegin(); it != themes.constEnd(); ++it) body += themeLi(QString(), it.key(), false);
        body += QStringLiteral("</ul>");
        PageMeta am;
        am.path = QStringLiteral("themen.html");
        am.description = shorten(tr("Alle %1 Themen auf %2").arg(themes.size()).arg(opt.title), 155);
        if (!writeText(out.filePath(QStringLiteral("themen.html")), shell(opt, QString(), tr("Alle Themen"), nav(QString(), QStringLiteral("\x01"), &noThemes), body, am), error))
            return false;
    }
    // Sitemap (nur mit bekannter Adresse: sie verlangt absolute Adressen) und robots.txt
    if (!base.isEmpty()) {
        QList<SitemapEntry> sm;
        QDate newest;
        for (const Item &it : items)
            if (it.lastmod.isValid() && (!newest.isValid() || it.lastmod > newest)) newest = it.lastmod;
        sm.append({ QString(), newest });
        sm.append({ QStringLiteral("themen.html"), newest });
        for (auto it = themes.constBegin(); it != themes.constEnd(); ++it) {
            QDate d;
            for (int i : it.value())
                if (items[i].lastmod.isValid() && (!d.isValid() || items[i].lastmod > d)) d = items[i].lastmod;
            sm.append({ QStringLiteral("themen/%1.html").arg(slug(it.key())), d });
        }
        for (const Item &it : items) sm.append({ it.file, it.lastmod });
        if (!writeText(out.filePath(QStringLiteral("sitemap.xml")), sitemapXml(base, sm), error)) return false;
    } else {
        QFile::remove(out.filePath(QStringLiteral("sitemap.xml")));
    }
    if (!writeText(out.filePath(QStringLiteral("robots.txt")), robotsTxt(base), error)) return false;
    // Suchindex für suche.php und suche.js
    QJsonArray rec;
    for (const Item &it : items)
        rec.append(QJsonObject{ { QStringLiteral("title"), it.title },
                                { QStringLiteral("url"), it.file },
                                { QStringLiteral("image"), it.image },
                                { QStringLiteral("kcal"), qRound(it.kcal) },
                                { QStringLiteral("tags"), QJsonArray::fromStringList(it.tags) },
                                { QStringLiteral("ingredients"), QJsonArray::fromStringList(it.ingredients) } });
    QJsonArray th;
    for (auto it = themes.constBegin(); it != themes.constEnd(); ++it)
        th.append(QJsonObject{ { QStringLiteral("label"), RecipeHtml::tagLabel(it.key()) },
                               { QStringLiteral("url"), QStringLiteral("themen/%1.html").arg(slug(it.key())) },
                               { QStringLiteral("count"), int(it.value().size()) } });
    const QJsonObject site{ { QStringLiteral("title"), opt.title },
                            { QStringLiteral("subtitle"), opt.subtitle },
                            { QStringLiteral("themes"), th },
                            { QStringLiteral("footer"), tr("Erstellt mit ViviaMeals") },
                            { QStringLiteral("legal"), opt.legal.enabled } };
    if (!writeText(out.filePath(QStringLiteral("daten/rezepte.json")),
                   QString::fromUtf8(QJsonDocument(QJsonObject{ { QStringLiteral("site"), site }, { QStringLiteral("recipes"), rec } }).toJson()), error))
        return false;
    if (!step()) return false;
    if (!writeText(out.filePath(QStringLiteral("assets/style.css")), QString::fromUtf8(kCss), error)) return false;
    if (!writeText(out.filePath(QStringLiteral("assets/suche.js")), QString::fromUtf8(kJs), error)) return false;
    if (!writeText(out.filePath(QStringLiteral("assets/logo.svg")), QString::fromUtf8(kLogo), error)) return false;
    // Logo des Programms bevorzugen
    QFile appLogo(QStringLiteral(":/icons/viviameals.svg"));
    if (appLogo.open(QIODevice::ReadOnly)) writeText(out.filePath(QStringLiteral("assets/logo.svg")), QString::fromUtf8(appLogo.readAll()), error);
    // Bild aus dem Über-Dialog, auf 210 Pixel Anzeigebreite angepasst (doppelte Auflösung für scharfe Bildschirme)
    {
        QImage koch(QStringLiteral(":/images/about-koch.jpg"));
        if (!koch.isNull()) {
            if (koch.width() > 420) koch = koch.scaledToWidth(420, Qt::SmoothTransformation);
            koch.save(out.filePath(QStringLiteral("assets/viviameals-koch.jpg")), "JPEG", 85);
        }
    }
    if (!writeText(out.filePath(QStringLiteral("suche.php")), QString::fromUtf8(kPhp), error)) return false;
    writeText(out.filePath(QStringLiteral("LIESMICH.txt")),
              tr("Diese Website wurde von ViviaMeals erzeugt.\n\n"
                 "Hochladen: den gesamten Ordnerinhalt per FTP/SFTP auf den Webserver kopieren.\n"
                 "Die Suche funktioniert im Browser sofort (JavaScript) und zusätzlich serverseitig über suche.php (PHP 7.4+).\n"
                 "Startseite: index.html\n"
                 "Suchmaschinen: sitemap.xml (nur mit eingetragener Adresse der Website) und robots.txt. Die robots.txt wirkt nur\n"
                 "im Hauptverzeichnis der Domain – liegt die Website in einem Unterordner, ihren Inhalt dort in die robots.txt übernehmen.\n"
                 "Die Sitemap am besten zusätzlich in der Google Search Console bzw. den Bing Webmaster Tools anmelden.\n"),
              nullptr);
    if (progress) progress(total, total);
    return true;
}

} // namespace WebsiteExport
