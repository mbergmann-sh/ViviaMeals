// ViviaMeals – Export-Dialoge: Website (ganze Sammlung) und LaTeX (einzelnes Rezept)
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 (siehe LICENSE)
#pragma once

#include "latexexport.h"
#include "recipe.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QRadioButton;
class QSpinBox;
class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

class WebsiteExportDialog : public QDialog
{
    Q_OBJECT
public:
    WebsiteExportDialog(const QStringList &filteredIds, QWidget *parent = nullptr);

protected:
    void accept() override;

private:
    QStringList m_filtered;
    QLineEdit *m_title, *m_subtitle, *m_author, *m_folder, *m_siteUrl;
    QCheckBox *m_nutrition, *m_open;
    QRadioButton *m_all, *m_onlyFiltered;
    QCheckBox *m_legal;
    QLineEdit *m_lName, *m_lStreet, *m_lZipCity, *m_lCountry, *m_lEmail, *m_lPhone, *m_lResponsible, *m_lHoster;
    QCheckBox *m_donate;
    QPlainTextEdit *m_donateText;
    QLineEdit *m_donateUrl;
};

class LatexExportDialog : public QDialog
{
    Q_OBJECT
public:
    LatexExportDialog(const Recipe &r, QWidget *parent = nullptr);

protected:
    void accept() override;

private:
    void updateMode();
    QString pickFile(QLineEdit *edit, const QString &title, const QString &filter, bool save);
    Recipe m_recipe;
    QComboBox *m_class;
    QRadioButton *m_modeChapter, *m_modeNewMaster, *m_modeStandalone;
    QCheckBox *m_register;
    QLineEdit *m_masterFile;
    QWidget *m_registerRow;
    QWidget *m_newMasterBox;
    QLineEdit *m_newMasterFile, *m_bookTitle, *m_subtitle, *m_author, *m_bgImage;
    QCheckBox *m_noDate, *m_toc, *m_glossary, *m_index;
    QPushButton *m_titleColor, *m_subtitleColor;
    QCheckBox *m_titleShadow;
    QWidget *m_titleImgBox;
    QCheckBox *m_titleImg;
    QDoubleSpinBox *m_tiWidth, *m_tiAbove, *m_tiBelow;
    class TitlePagePreview *m_titlePreview;
    QComboBox *m_bgTarget, *m_bgPlacement;
    QDoubleSpinBox *m_bgWidth, *m_bgLeft, *m_bgBottom;
    QCheckBox *m_bgBinding, *m_bgTrim;
    class QSlider *m_bgScale;
    QLabel *m_bgMaxInfo;
    QPushButton *m_bgCropButton;
    QRectF m_bgCrop;
    int m_bgRotation = 0;
    bool m_updatingBg = false;
    void cropBackground();
    QComboBox *m_heading, *m_chapter;
    QCheckBox *m_newPage;
    QWidget *m_chapterRow;
    QWidget *m_chapterLabel = nullptr;
    void fillChapters();
    void growToFit();
    class QScrollArea *m_scroll = nullptr;
    QWidget *m_bgOptions;
    class BackgroundPreview *m_bgPreview;
    void updateBackground();
    QString m_bgCachePath;
    QImage m_bgCache;
    LatexExport::MasterOptions masterOptions() const;
    QSpinBox *m_bcor;
    QCheckBox *m_image, *m_nutrition, *m_source, *m_indexEntries;
    QLineEdit *m_file;
    QString m_base;            // Dateiname des Rezepts ohne Endung
    bool m_fileEdited = false; // Rezeptdatei von Hand geändert
    void proposeFile();
};
