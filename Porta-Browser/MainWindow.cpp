#include "MainWindow.h"

#include <QApplication>
#include <QTimer>
#include <QProcess>
#include <QVBoxLayout>
#include <QDateTime>
#include <QLineEdit>
#include <QWebEngineView>
#include <QTabWidget>
#include <QWidget>
#include <QUrl>
#include <QToolButton>
#include "DatabaseManager.h"
#include <QStandardPaths>
#include <QShortcut>
#include <QKeySequence>
#include <QKeyCombination>
#include <QWebEngineProfile>
#include <QWebEnginePage>
#include <QDebug>
#include <QWebEngineDownloadRequest>
#include <QFileDialog>
#include <QJsonDocument>
#include <QFileInfo>
#include <QDir>
#include <QScrollArea>
#include <QLayoutItem>
#include <QPushButton>
#include <QFontMetrics>
#include <QCheckBox>
#include <QWebEngineCookieStore>
#include <QWebEngineSettings>
#include <functional>
#include <memory>
#include <QWebEnginePermission>
#include <QWebEngineFullScreenRequest>
#include <QMenu>
#include "adblocker.h"
#include "filterlists.h"
#include <QProgressBar>
#include <QLabel>
#include <QStandardItemModel>
#include <QCompleter>
#include <QAbstractItemView>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonObject>
#include <QVersionNumber>
#include <QMessageBox>


namespace {
    class ElidedButton : public QPushButton {
    public:
        ElidedButton(const QString &fullText, QWidget *parent = nullptr)
            : QPushButton(parent), m_full(fullText)
        {
            setFlat(true);
            setCursor(Qt::PointingHandCursor);
            setToolTip(fullText);
            setStyleSheet("text-align: left; padding: 4px; border: none;");
            setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            updateText();
        }

    protected:
        void resizeEvent(QResizeEvent *e) override {
            QPushButton::resizeEvent(e);
            updateText();
        }

    private:
        void updateText() {
            const QFontMetrics fm(font());
            QString t = fm.elidedText(m_full, Qt::ElideRight, qMax(0, width() - 12));
            t.replace("&", "&&");
            setText(t);
        }

        QString m_full;
    };
}

namespace {
    void updateTabTitle(QTabWidget *tabs, QWebEngineView *view) {
        const int i = tabs->indexOf(view);
        if (i == -1) return;

        QString title = view->title();
        if (title.length() > 10)
            title = title.left(10) + "...";
        title.replace("&", "&&");

        if (view->property("pinned").toBool())
            title = "📌 " + title;

        if (view->property("private").toBool()) title = "🕶 " + title;

        tabs->setTabText(i, title);
    }
}

namespace {
    class BrowserPage : public QWebEnginePage {
    public:
        using CreateTabFn = std::function<QWebEnginePage *()>;

        BrowserPage(QWebEngineProfile *profile, CreateTabFn createTab, QObject *parent = nullptr)
    : QWebEnginePage(profile, parent), m_createTab(std::move(createTab))
        {
            connect(this, &QWebEnginePage::permissionRequested, this, [this](const QWebEnginePermission &p) {
                using Type = QWebEnginePermission::PermissionType;
                QString what;
                switch (p.permissionType()) {
                case Type::MediaAudioCapture:      what = "your microphone"; break;
                case Type::MediaVideoCapture:      what = "your camera"; break;
                case Type::MediaAudioVideoCapture: what = "your camera and microphone"; break;
                case Type::Geolocation:            what = "your location"; break;
                case Type::Notifications:          what = "notifications"; break;
                case Type::ClipboardReadWrite:     what = "your clipboard"; break;
                default: p.deny(); return;
                }

                auto *box = new QMessageBox(QMessageBox::Question, "Permission",
                    p.origin().host() + " wants to access " + what + ". Allow?",
                    QMessageBox::Yes | QMessageBox::No, qobject_cast<QWidget *>(this->parent()));
                box->setTextFormat(Qt::PlainText);
                box->setDefaultButton(QMessageBox::No);
                box->setAttribute(Qt::WA_DeleteOnClose);
                connect(box, &QMessageBox::finished, this, [box, p]() {
                    if (box->clickedButton() == box->button(QMessageBox::Yes)) p.grant();
                    else p.deny();
                });
                box->open();
            });
        }

    protected:
        QWebEnginePage *createWindow(WebWindowType) override {
            return m_createTab ? m_createTab() : nullptr;
        }
        bool acceptNavigationRequest(const QUrl &url, NavigationType type,
                             bool isMainFrame) override {
            return QWebEnginePage::acceptNavigationRequest(url, type, isMainFrame);
        }

    private:
        CreateTabFn m_createTab;
    };
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    m_profile = new QWebEngineProfile("PortaBrowser", this);
    m_profile->setPersistentStoragePath(dir + "/webdata");
    m_profile->setCachePath(dir + "/cache");
    m_profile->setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies);
    auto *privateProfile = new QWebEngineProfile(this);
    privateProfile->settings()->setAttribute(QWebEngineSettings::HyperlinkAuditingEnabled, false);
    privateProfile->settings()->setAttribute(QWebEngineSettings::WebRTCPublicInterfacesOnly, true);
    if (!m_db.open(dir + "/browser.db") || !m_db.createTables()) {
        qWarning() << "Internal service: m_db.open or createTables failed!";
    } else {
        currentsearchengine = m_db.loadsearchengine();
        currenthotkeyurl = m_db.loadhotkey();
    }
    curreentadblockerstate = m_db.loadadblockstate();
    if (curreentadblockerstate) {
        m_adBlocker = new AdBlocker(this);
        m_adBlocker->loadList(dir + "/easylist.txt");
        m_adBlocker->loadList(dir + "/easyprivacy.txt");
        m_adBlocker->install(m_profile);
        updateFilterLists(dir, this);
        qWarning() << "Adblocker activated";
    } else {
        qWarning() << "Adblocker not activated";
    }

    m_profile->settings()->setAttribute(QWebEngineSettings::HyperlinkAuditingEnabled, false);
    m_profile->settings()->setAttribute(QWebEngineSettings::WebRTCPublicInterfacesOnly, true);


    if (currentsearchengine.isEmpty()) {
        currentsearchengine = "https://search.brave.com";
    }

    if (currenthotkeyurl.isEmpty()) {
        currenthotkeyurl = "empty";
    }

    const QList<LastTabs> entries = m_db.loadlasttabs();

    bool oldadblockstate = m_db.loadadblockstate();

    m_savedBlockCount = m_db.getadBlockCount(1);

    auto *central = new QWidget(this);
    auto *progress = new QProgressBar(central);
    auto *layout = new QVBoxLayout(central);
    auto *searchengine = new QLineEdit(central);
    auto *colornumber = new QLineEdit(central);
    auto *color = new QLineEdit(central);
    auto *closesettings = new QToolButton(central);
    auto *linedit = new QLineEdit(central);
    auto *model = new QStandardItemModel(this);
    auto *completer = new QCompleter(model, this);
    auto *findlinedit = new QLineEdit;
    auto *tabwidget = new QTabWidget(central);
    auto *newtab = new QToolButton(tabwidget);
    auto *closeall = new QToolButton(tabwidget);
    auto *historybutton = new QToolButton(tabwidget);
    auto *goback = new QToolButton(tabwidget);
    auto *goforward = new QToolButton(tabwidget);
    auto *reload = new QToolButton(tabwidget);
    auto *rightcorner = new QWidget(tabwidget);
    auto *historyContent = new QWidget;
    auto *historyScroll = new QScrollArea(central);
    auto *bookmarkscroll = new QScrollArea(central);
    auto *bookmarkContent = new QWidget;
    auto *rightlayout = new QHBoxLayout(rightcorner);
    auto *leftcorner = new QWidget(tabwidget);
    auto *leftlayout = new QHBoxLayout(leftcorner);
    auto *star = new QToolButton(tabwidget);
    auto *darkmode = new QToolButton(central);
    auto *lightmode = new QToolButton(central);
    auto *bookmarkbutton = new QToolButton(tabwidget);
    auto *disableclosebutton = new QCheckBox("Keep browser open when closing last tab", central);
    auto *disableclosedescription = new QLabel("If disabled, after you close the last tab, the browser closes.\n", central);
    auto *invertlayoutbutton = new QCheckBox("Flip tab bar controls", central);
    auto *invertlayoutdescription = new QLabel("From the left to the right and from the right to the left.\n", central);
    auto *disabletabrestoring = new QCheckBox("Disable tab restoring", central);
    auto *disabletabrestoringdescription = new QLabel("Your tabs will be gone after closing...\n", central);
    auto *resetallcookies = new QToolButton(central);
    auto *hotkeyurledit = new QLineEdit(central);
    auto *hotkeybutton = new QToolButton(central);
    auto *closebookmarks = new QToolButton(central);
    auto *mutesound = new QToolButton(tabwidget);
    auto *deletehistory = new QToolButton(central);
    auto *resetadblockcount = new QToolButton(central);
    auto *visitmeongithub = new QToolButton(central);
    auto *getforandroid = new QToolButton(central);
    auto *savehistorybutton = new QCheckBox("Enable History" ,central);
    auto *enableadblockerbutton = new QCheckBox("Enable Ad- & Track- blocker" ,central);
    auto *adblockcount = new QLabel(central);
    auto *settingsBar = new QWidget(central);
    auto *settingsBarLayout = new QHBoxLayout(settingsBar);
    auto *restartnow = new QToolButton(central);
    auto *adblockdescription = new QLabel("Powered by easylist.to\nAds on Youtube may show up short.\nRestart to apply.\n" ,central);
    auto *shortcuts = new QLabel("Shortcuts:\nCTRL + B: Opens the bookmark page\nCTRL + Q: Opens the history\nCTRL + Shift + N: Opens a new private tab\nCTRL + Shift + Your number (Set it in the bookmark-menu): Opens the webside you have chosen\nCTRL + Shift + H: Delete history\nCTRL + arrow left / right: Go to the previous / next Tab\nCTRL + F: Search on the current page\nESC Close submenus or the search on page function\nCTRL + W / CTRL + F4: Close the current tab\nCTRL + T Opens a new Tab\nF5 / CTRL + R: Reload\nCTRL + S: Save the current page\nCTRL + 1-8: Opens the tabs 1-8\nCTRL + 9: Brings you to the newest tab\nCTRL + D: Mark / Unmark as bookmark\n\nMade by Joshi7479 in C++ with Qt and QtWebEngine, based on Chromium." ,central);
    auto *prev = new QToolButton;
    auto *next = new QToolButton;
    auto *closeButton = new QToolButton;
    auto *settingsbutton = new QToolButton(central);
    auto *findBar = new QWidget(central);
    auto *findLayout = new QHBoxLayout(findBar);
    auto *findResult = new QLabel(findBar);
    auto *newtabshortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_T), this);
    auto *hotkeyshortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_H), this);
    auto *reloadshortcut = new QShortcut(QKeySequence(Qt::Key_F5), this);
    auto *reloadshortcut2 = new QShortcut(QKeySequence(Qt::Key_R | Qt::CTRL), this);
    auto *closetab = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_W), this);
    auto *closetab2 = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_F4), this);
    auto *tab1 = new QShortcut(QKeySequence(Qt::Key_1 | Qt::CTRL), this);
    auto *tab2 = new QShortcut(QKeySequence(Qt::Key_2 | Qt::CTRL), this);
    auto *tab3 = new QShortcut(QKeySequence(Qt::Key_3 | Qt::CTRL), this);
    auto *tab4 = new QShortcut(QKeySequence(Qt::Key_4 | Qt::CTRL), this);
    auto *tab5 = new QShortcut(QKeySequence(Qt::Key_5 | Qt::CTRL), this);
    auto *tab6 = new QShortcut(QKeySequence(Qt::Key_6 | Qt::CTRL), this);
    auto *tab7 = new QShortcut(QKeySequence(Qt::Key_7 | Qt::CTRL), this);
    auto *tab8 = new QShortcut(QKeySequence(Qt::Key_8 | Qt::CTRL), this);
    auto *newesttab = new QShortcut(QKeySequence(Qt::Key_9 | Qt::CTRL), this);
    auto *nexttab = new QShortcut(QKeySequence(Qt::Key_Right | Qt::CTRL), this);
    auto *lasttab = new QShortcut(QKeySequence(Qt::Key_Left | Qt::CTRL), this);
    auto *addorremovebookmark = new QShortcut(QKeySequence(Qt::Key_D | Qt::CTRL), this);
    auto *deletehistoryshortcut = new QShortcut(QKeySequence(QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier, Qt::Key_H)), this);
    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    auto *escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), findBar);
    auto *savshortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_S), this);
    auto *closeshortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    auto *muteshortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_M), this);
    auto *zoomIn = new QShortcut(QKeySequence::ZoomIn, this);
    auto *zoomOut = new QShortcut(QKeySequence::ZoomOut, this);
    auto *zoomIn2 = new QShortcut(QKeySequence(Qt::Key_Up | Qt::CTRL), this);
    auto *zoomOut2 = new QShortcut(QKeySequence(Qt::Key_Down | Qt::CTRL), this);
    auto *zoomReset = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_0), this);
    auto *devShortcut = new QShortcut(QKeySequence(Qt::Key_F12), this);
    auto *privateShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N), this);
    auto *historyshortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q), this);
    auto *bookmarkshortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_B), this);
    QMessageBox::StandardButton darkorlightmode;
    QMessageBox::StandardButton useadblock;
    QMessageBox::StandardButton opensettings;
    auto nextPrivate = std::make_shared<bool>(false);

    m_historyLayout = new QVBoxLayout(historyContent);
    m_bookmarkLayout = new QVBoxLayout(bookmarkContent);

    QTabBar *bar = tabwidget->tabBar();
    bar->setContextMenuPolicy(Qt::CustomContextMenu);

    completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    completer->setCompletionRole(Qt::UserRole);
    linedit->setCompleter(completer);

    progress->setRange(0, 100);
    progress->setTextVisible(false);
    progress->setFixedHeight(3);
    progress->hide();

    rightlayout->setContentsMargins(0, 0, 0, 0);
    rightlayout->setSpacing(2);
    rightlayout->addWidget(mutesound);
    rightlayout->addWidget(bookmarkbutton);
    rightlayout->addWidget(hotkeybutton);
    rightlayout->addWidget(star);
    rightlayout->addWidget(historybutton);
    rightlayout->addWidget(settingsbutton);

    leftlayout->addWidget(goback);
    leftlayout->addWidget(reload);
    leftlayout->addWidget(goforward);
    leftlayout->addWidget(closeall);
    leftlayout->addWidget(newtab);
    leftlayout->setContentsMargins(0, 0, 0, 0);
    leftlayout->setSpacing(2);

    escShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    getforandroid->setText("Download for Android");
    resetadblockcount->setText("Reset Adblockcounter");
    darkmode->setText("Reset colors (Dark Theme)");
    lightmode->setText("Reset colors (Light Theme)");
    visitmeongithub->setText("Check for Updates");
    bookmarkbutton->setText("📚");
    mutesound->setText("🔊");
    hotkeybutton->setText("⌘");
    star->setText("⭐");
    historybutton->setText("≡");
    closesettings->setText("X");
    closebookmarks->setText("X");
    closeall->setText("X");
    newtab->setText("+");
    goback->setText("<");
    reload->setText("⟳");
    goforward->setText(">");
    colornumber->setPlaceholderText("Which color do you want to change? 1: Primary, 2: Secondary (Low contrast recommended), 3: Text (High contrast recommended)");
    color->setPlaceholderText("Hex code for the color you want.");
    restartnow->setText("Restart now to apply");
    deletehistory->setText("Delete the history");
    resetallcookies->setText("Delete all cookies");
    hotkeyurledit->setPlaceholderText("Set hotkey URL || Leave blank to disable");
    prev->setText("▲");
    next->setText("▼");
    closeButton->setText("✕");
    settingsbutton->setText("⚙️");
    searchengine->setPlaceholderText("Search-Engine");
    linedit->setPlaceholderText("URL or search");
    findlinedit->setPlaceholderText("Search here...");
    if (currenthotkeyurl == "empty") {
        hotkeybutton->hide();
    } else {
        hotkeyurledit->setText(currenthotkeyurl);
    }

    tabwidget->setTabsClosable(false);
    tabwidget->setMovable(true);

    settingsBar->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    settingsBarLayout->setContentsMargins(0, 0, 0, 0);
    settingsBarLayout->setSpacing(2);
    settingsBarLayout->addStretch();
    settingsBarLayout->addWidget(getforandroid);
    settingsBarLayout->addWidget(lightmode);
    settingsBarLayout->addWidget(darkmode);
    settingsBarLayout->addWidget(resetadblockcount);
    settingsBarLayout->addWidget(savehistorybutton);
    settingsBarLayout->addWidget(resetallcookies);
    settingsBarLayout->addWidget(deletehistory);
    settingsBarLayout->addWidget(visitmeongithub);
    settingsBarLayout->addWidget(closebookmarks);
    settingsBarLayout->addWidget(closesettings);
    settingsBarLayout->addWidget(restartnow);

    historyScroll->setWidgetResizable(true);
    historyScroll->setWidget(historyContent);
    historyScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    bookmarkscroll->setWidgetResizable(true);
    bookmarkscroll->setWidget(bookmarkContent);
    bookmarkscroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    layout->insertWidget(layout->indexOf(tabwidget), findBar);
    layout->setSpacing(4);
    layout->addWidget(settingsBar);
    layout->addWidget(searchengine);
    layout->addWidget(historyScroll, 1);
    layout->addWidget(bookmarkscroll, 1);
    layout->addWidget(progress);
    layout->addWidget(linedit);
    layout->addWidget(tabwidget, 1);
    layout->addWidget(searchengine);
    layout->addWidget(hotkeyurledit);
    layout->addWidget(colornumber);
    layout->addWidget(color);
    layout->addWidget(enableadblockerbutton);
    layout->addWidget(adblockdescription);
    layout->addWidget(adblockcount);
    layout->addWidget(disabletabrestoring);
    layout->addWidget(disabletabrestoringdescription);
    layout->addWidget(invertlayoutbutton);
    layout->addWidget(invertlayoutdescription);
    layout->addWidget(disableclosebutton);
    layout->addWidget(disableclosedescription);
    layout->addWidget(shortcuts);

    setCentralWidget(central);

    shortcuts->hide();
    searchengine->hide();
    enableadblockerbutton->hide();
    savehistorybutton->hide();
    disabletabrestoring->hide();
    invertlayoutbutton->hide();
    disableclosebutton->hide();
    adblockdescription->hide();
    invertlayoutdescription->hide();
    disabletabrestoringdescription->hide();
    disableclosedescription->hide();
    adblockcount->hide();
    findBar->hide();
    bookmarkContent->hide();
    bookmarkscroll->hide();
    settingsBar->hide();
    searchengine->hide();
    hotkeyurledit->hide();
    historyScroll->hide();
    restartnow->hide();
    color->hide();
    colornumber->hide();
    getforandroid->hide();

    findLayout->setContentsMargins(0, 0, 0, 0);
    findLayout->setSpacing(2);
    findLayout->addWidget(findlinedit, 1);
    findLayout->addWidget(findResult);
    findLayout->addWidget(prev);
    findLayout->addWidget(next);
    findLayout->addWidget(closeButton);

    curreentadblockerstate = m_db.loadadblockstate();
    currentsavehistorystate = m_db.loadsavehistorystate();
    invertlayout = m_db.loadinvertlayoutstate();
    disabletabrestoringstate = m_db.loaddisablerestorestate();
    disableclosestate = m_db.loaddisableclosestate();

    enableadblockerbutton->setChecked(curreentadblockerstate);
    savehistorybutton->setChecked(currentsavehistorystate);
    invertlayoutbutton->setChecked(invertlayout);
    disabletabrestoring->setChecked(disabletabrestoringstate);
    disableclosebutton->setChecked(disableclosestate);

    restartnow->setStyleSheet(
        "QToolButton {"
            "background-color: #F00000;"
            "color: #FFFFFF"
            "}");

    QString savedprimarycolor = m_db.getColorById(1);
    QString savedsecondarycolor = m_db.getColorById(2);
    QString savedtextcolor = m_db.getColorById(3);

    if (savedprimarycolor != "") {
        currentprimarycolor = savedprimarycolor;
    }

    if (savedsecondarycolor != "") {
        currentsecondarycolor = savedsecondarycolor;
    }

    if (savedtextcolor != "") {
        currenttextcolor = savedtextcolor;
    }

    auto applyStyle = [this, darkmode, lightmode]() {
        const QString style = QString(
        "QToolButton {"
            "background-color: %1;"
            "color: %3;"
            "border: 2px solid %2;"
            "border-radius: 8px;"
            "padding: 2px;"
            "}"
            "QTabBar::tab {"
            "background: %1;"
            "color: %3;"
            "padding: 6px 6px 6px 20px;"
            "border: none;"
            "border-top: 3px solid %1;"
            "border-top-left-radius: 6px;"
            "border-top-right-radius: 6px;"
            "}"
            "QTabBar::tab:selected {"
            "border-color: %2;"
            "border-top: 3px solid %2;"
            "}"
            "QTabBar::tab:!selected {"
            "margin-top: 2px;"
            "}"
            "QToolButton#tabClose {"
            "background: transparent;"
            "border: none;"
            "border-radius: 8px;"
            "padding: 0px;"
            "}"
            "QToolButton#tabClose:hover {"
            "background: %2;"
            "}"
            "QToolButton:hover {"
            "border-color: %3;"
            "}"
            "QLabel {"
            "color: %3;"
            "}"
            "QCheckBox {"
            "color: %3;"
            "}"
            "QProgressBar {"
            "background: transparent;"
            "border: none"
            "}"
            "QProgressBar::chunk {"
            "background: %3"
            "}"
            "QLineEdit {"
            "background-color: %1;"
            "color: %3;"
            "border: 2px solid %2;"
            "border-radius: 8px;"
            "}").arg(currentprimarycolor, currentsecondarycolor, currenttextcolor);
        qApp->setStyleSheet(style);
        darkmode->setStyleSheet(
            "QToolButton {"
            "background-color: #000000;"
            "color: #FFFFFF;"
            "border: 2px solid #0050F0;"
            "border-radius: 8px;"
            "}");
        lightmode->setStyleSheet(
            "QToolButton {"
            "background-color: #FFFFFF;"
            "color: #000000;"
            "border: 2px solid #0050F0;"
            "border-radius: 8px;"
            "}");

    };

    isfirstrun = m_db.isfirstrun();

    applyStyle();

    if (isfirstrun) {
        QTimer::singleShot(0, this, [this, applyStyle, settingsbutton, enableadblockerbutton]() {
            const auto darkorlightmode = QMessageBox::question(
                this,
                "Dark- or Lightmode?",
                "Welcome to Porta-Browser! Do you want to use the lightmode (only recommended if your device is set to light mode!)?",
                QMessageBox::Yes | QMessageBox::No);

            if (darkorlightmode == QMessageBox::Yes) {
                currentprimarycolor = "#FFFFFF";
                currentsecondarycolor = "#0050F0";
                currenttextcolor = "#000000";
                applyStyle();
            }

            const auto useadblock = QMessageBox::question(
                this,
                "Use Adblocker",
                "Do you want to use the ad- and trackingblocker?",
                QMessageBox::Yes | QMessageBox::No);

            if (useadblock == QMessageBox::No) {
                m_db.saveadblockstate(false);
                curreentadblockerstate = false;
                enableadblockerbutton->setChecked(false);
            }

            const auto opensettings = QMessageBox::question(
                this,
                "Open Settings",
                "Do you want to configure your experience in the settings before starting?",
                QMessageBox::Yes | QMessageBox::No);

            if (opensettings == QMessageBox::Yes) {
                settingsbutton->click();
            }

            QMessageBox::information(this, "Welcome to Porta-Browser", "Enjoy your Porta-Browser experience!");
        });
    }

    const QList<QToolButton *> iconButtons = {
        goback, reload, goforward, closeall, newtab,
        mutesound, bookmarkbutton, hotkeybutton, star, historybutton, settingsbutton
    };
    for (auto *b : iconButtons) {
        b->setFixedSize(32, 32);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }

    tabwidget->setCornerWidget(nullptr, Qt::TopLeftCorner);
    tabwidget->setCornerWidget(nullptr, Qt::TopRightCorner);

    if (invertlayout) {
        tabwidget->setCornerWidget(rightcorner, Qt::TopLeftCorner);
        tabwidget->setCornerWidget(leftcorner,  Qt::TopRightCorner);
    } else {
        tabwidget->setCornerWidget(rightcorner, Qt::TopRightCorner);
        tabwidget->setCornerWidget(leftcorner,  Qt::TopLeftCorner);
    }

    rightcorner->show();
    leftcorner->show();

    checkForUpdates(false);

    linedit->installEventFilter(this);

    auto find = [tabwidget, findBar, findlinedit](bool backward) {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (!v || findBar->isHidden()) return;

        QWebEnginePage::FindFlags flags;
        if (backward) flags |= QWebEnginePage::FindBackward;
        v->findText(findlinedit->text(), flags);
    };

    auto closeFind = [tabwidget, findBar, findResult]() {
        if (findBar->isHidden()) return;
        findBar->hide();
        findResult->clear();
        for (int i = 0; i < tabwidget->count(); ++i) {
            if (auto *v = qobject_cast<QWebEngineView *>(tabwidget->widget(i)))
                v->findText(QString());
        }
    };

    auto closeFindAndFocus = [tabwidget, closeFind]() {
        closeFind();
        if (auto *w = tabwidget->currentWidget()) w->setFocus();
    };

    connect(findShortcut, &QShortcut::activated, this,
            [tabwidget, findBar, findlinedit, find]() {
        if (tabwidget->isHidden()) return;
        findBar->show();
        findlinedit->setFocus();
        findlinedit->selectAll();
        find(false);
    });

    connect(bookmarkshortcut, &QShortcut::activated, this, [bookmarkbutton, closesettings] {
        closesettings->click();
        bookmarkbutton->click();
    });

    connect(historyshortcut, &QShortcut::activated, this, [historybutton, closesettings, closebookmarks] {
        closesettings->click();
        closebookmarks->click();
        historybutton->click();
    });

    connect(darkmode, &QToolButton::clicked, this, [this, applyStyle]() {
        currentprimarycolor = "#000000";
        currentsecondarycolor = "#0050F0";
        currenttextcolor = "#FFFFFF";
        m_db.addColor(1, currentprimarycolor);
        m_db.addColor(2, currentsecondarycolor);
        m_db.addColor(3, currenttextcolor);
        applyStyle();
    });

    connect(resetadblockcount, &QToolButton::clicked, this, [this, adblockcount]() {
        m_savedBlockCount = 0;
        if (m_adBlocker) m_adBlocker->resetCount();
        m_db.saveadblockcount(0);
        adblockcount->setText(tr("Blocked ad & tracker requests: %1").arg(0));
    });

    connect(lightmode, &QToolButton::clicked, this, [this, applyStyle]() {
        currentprimarycolor = "#FFFFFF";
        currentsecondarycolor = "#0050F0";
        currenttextcolor = "#000000";
        m_db.addColor(1, currentprimarycolor);
        m_db.addColor(2, currentsecondarycolor);
        m_db.addColor(3, currenttextcolor);
        applyStyle();
    });

    connect(savshortcut, &QShortcut::activated, this, [this] {
        saveCurrentPage();
    });

    connect(escShortcut, &QShortcut::activated, this, closeFindAndFocus);

    connect(findlinedit, &QLineEdit::textChanged, this, [find]() { find(false); });
    connect(findlinedit, &QLineEdit::returnPressed, this, [find]() {
        find(QApplication::keyboardModifiers() & Qt::ShiftModifier);
    });
    connect(next, &QToolButton::clicked, this, [find]() { find(false); });
    connect(prev, &QToolButton::clicked, this, [find]() { find(true); });
    connect(closeButton, &QToolButton::clicked, this, closeFindAndFocus);

    connect(tabwidget, &QTabWidget::currentChanged, this, closeFind);
    connect(historybutton, &QToolButton::clicked, this, closeFind);
    connect(bookmarkbutton, &QToolButton::clicked, this, closeFind);

    connect(linedit, &QLineEdit::returnPressed, this, [this, tabwidget, linedit]() {
        auto *current = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (!current) return;

        const QString input = linedit->text().trimmed();
        if (input.isEmpty()) return;

        const bool looksLikeUrl =
            !input.contains(' ') &&
            (input.contains('.') || input.startsWith("localhost") || input.contains("://"));



        if (looksLikeUrl) {
            current->load(QUrl::fromUserInput(input));
        } else {
            QString base = currentsearchengine;
            while (base.endsWith('/')) base.chop(1);
            const QString searchUrl =
                base + "/search?q=" + QString::fromUtf8(QUrl::toPercentEncoding(input));
            current->load(QUrl(searchUrl));
        }
    });

    connect(linedit, &QLineEdit::textEdited, this, [this, model](const QString &input) {
        model->clear();
        const QString query = input.trimmed();
        if (query.isEmpty()) return;

        for (const auto &[url, name] : m_db.suggest(query)) {
            auto *item = new QStandardItem(name + " - " + url);
            item->setData(url, Qt::UserRole);
            model->appendRow(item);
        }
    });

    connect(completer->popup(), &QAbstractItemView::clicked, this, [linedit]() {
        emit linedit->returnPressed();
    });

    auto updateUrlBarStyle = [linedit](const QUrl &u) {
        if (u.scheme() == "http")
            linedit->setStyleSheet("QLineEdit { border-color: #F00000; color: white; }");
        else
            linedit->setStyleSheet("");
    };

    auto onDownload = [this, rightlayout](QWebEngineDownloadRequest *download) {
        auto downloadview = new QLabel;
        auto canceldownloadbutton = new QToolButton;
        canceldownloadbutton->setIconSize(QSize(16, 16));
        canceldownloadbutton->setText("X");
        rightlayout->addWidget(downloadview);
        rightlayout->addWidget(canceldownloadbutton);
        const QString dlDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        const QString path = QFileDialog::getSaveFileName(
            this, tr("Download file to"), dlDir + "/" + download->suggestedFileName());

        if (path.isEmpty()) {
            download->cancel();
            return;
        }

        const QFileInfo fi(path);
        download->setDownloadDirectory(fi.absolutePath());
        download->setDownloadFileName(fi.fileName());

        connect(canceldownloadbutton, &QToolButton::clicked, this, [canceldownloadbutton, downloadview, download] {
            download->cancel();
            downloadview->deleteLater();
            canceldownloadbutton->deleteLater();
        });

        connect(download, &QWebEngineDownloadRequest::receivedBytesChanged, this, [download, downloadview] {
            double received = download->receivedBytes() / 1e9;
            double total = download->totalBytes() / 1e9;
            QString name = download->downloadFileName();
            if (name.length() > 10)
                name = name.left(10) + "...";
            name.replace("&", "&&");
            downloadview->setText(QString(" |%3: %1 / %2 GB| ")
                          .arg(received, 0, 'f', 2)
                          .arg(total, 0, 'f', 2)
                          .arg(name));
            downloadview->show();
            qDebug() << download->receivedBytes() << "/" << download->totalBytes();
        });

        connect(download, &QWebEngineDownloadRequest::isFinishedChanged, this, [download, canceldownloadbutton, downloadview] {
            if (download->state() == QWebEngineDownloadRequest::DownloadCompleted) {
                qDebug() << "Done:" << download->downloadDirectory() + "/" + download->downloadFileName();
            }
            else if (download->state() == QWebEngineDownloadRequest::DownloadInterrupted) {
                qDebug() << "Failed:" << download->interruptReasonString();
                downloadview->setText("Download failed!");
            }
            downloadview->deleteLater();
            canceldownloadbutton->deleteLater();
        });

        download->accept();
    };

    connect(m_profile, &QWebEngineProfile::downloadRequested, this, onDownload);
    connect(privateProfile, &QWebEngineProfile::downloadRequested, this, onDownload);

    connect(tabwidget, &QTabWidget::currentChanged, this,
        [this, star, tabwidget, mutesound, linedit, updateUrlBarStyle](int i) {
        if (auto *v = qobject_cast<QWebEngineView *>(tabwidget->widget(i))) {
            linedit->setText(v->url().toString());
            updateUrlBarStyle(v->url());
            star->setText(m_db.bookmarkExists(v->url().toString()) ? "🌟" : "⭐");
        } else {
            linedit->clear();
            updateUrlBarStyle(QUrl());
            star->setText("⭐");
        }

        auto *currentview = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (currentview && currentview->page()) {
            const bool muted = currentview->page()->isAudioMuted();
            mutesound->setText(muted ? "🔇" : "🔊");
        }
    });

    connect(goback, &QToolButton::clicked, this, [tabwidget]() {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (v) v->back();
    });

    connect(goforward, &QToolButton::clicked, this, [tabwidget]() {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (v) v->forward();
    });

    connect(reload, &QToolButton::clicked, this, [tabwidget]() {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (v) v->reload();
    });

    connect(reloadshortcut, &QShortcut::activated, this, [tabwidget]() {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (v) v->reload();
    });

    connect(reloadshortcut2, &QShortcut::activated, this, [tabwidget]() {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (v) v->reload();
    });

    connect(disableclosebutton, &QCheckBox::clicked, this, [this](bool checked) {
        m_db.savedisableclosestate(checked);
        disableclosestate = checked;
    });

    connect(invertlayoutbutton, &QCheckBox::clicked, this, [this](bool checked) {
        m_db.saveinvertlayoutstate(checked);
        invertlayout = checked;
    });

    connect(disabletabrestoring, &QCheckBox::clicked, this, [this](bool checked) {
        m_db.savedisablerestorestate(checked);
        disabletabrestoringstate = checked;
    });

    connect(savehistorybutton, &QCheckBox::clicked, this, [this](bool checked) {
        m_db.savesavehistorystate(checked);
        currentsavehistorystate = checked;
    });

    connect(colornumber, &QLineEdit::textEdited, this, [this, colornumber](const QString &input) {
        bool isInt = false;
        int number = input.toInt(&isInt);
        if (number < 1 || number > 3 || !isInt) {
            colornumber->setText("");
            colornumber->setPlaceholderText("Please insert a valid number between 1 and 3");
            return;
        }
        currentcolorid = number;
    });

    connect(color, &QLineEdit::returnPressed, this, [this, color, applyStyle]() {
        QString colorhex = color->text().trimmed();
        if (!colorhex.startsWith('#'))
            colorhex = "#" + colorhex;

        if (colorhex.length() != 7 || !QColor::isValidColorName(colorhex)) {
            color->clear();
            color->setPlaceholderText("Please enter a valid Hex code (e.g. #000000 or 000000)");
            return;
        }

        m_db.addColor(currentcolorid, colorhex);

        if (currentcolorid == 1) currentprimarycolor = colorhex;
        else if (currentcolorid == 2) currentsecondarycolor = colorhex;
        else if (currentcolorid == 3) currenttextcolor = colorhex;

        applyStyle();
    });

    connect(enableadblockerbutton, &QCheckBox::clicked, this, [this, restartnow, oldadblockstate](bool checked) {
        if (oldadblockstate != checked) {
            restartnow->show();
        } else {
            restartnow->hide();
        }
        m_db.saveadblockstate(checked);
        curreentadblockerstate = checked;
    });

    connect(resetallcookies, &QToolButton::clicked, this, [this]() {
        m_profile->cookieStore()->deleteAllCookies();
    });

    auto addNewTab = std::make_shared<std::function<QWebEngineView *(const QUrl &)>>();

    *addNewTab = [this, tabwidget, star, nextPrivate, privateProfile, progress, linedit, rightcorner, mutesound,
              leftcorner, layout, addNewTab, updateUrlBarStyle]
         (const QUrl &url) -> QWebEngineView * {
        auto *view = new QWebEngineView(tabwidget);

        const bool isPrivate = *nextPrivate;
        *nextPrivate = false;
        view->setProperty("private", isPrivate);

        auto *page = new BrowserPage(isPrivate ? privateProfile : m_profile,
            [addNewTab, nextPrivate, isPrivate]() -> QWebEnginePage * {
                *nextPrivate = isPrivate;
                return (*addNewTab)(QUrl())->page();
            },
            view);
        view->setPage(page);
        view->settings()->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);

        connect(page, &QWebEnginePage::audioMutedChanged, this, [view, mutesound, tabwidget](bool muted) {
            if (tabwidget->currentWidget() == view) {
                mutesound->setText(muted ? "🔇" : "🔊");
            }
        });

        connect(view->page(), &QWebEnginePage::fullScreenRequested, this,
        [this, tabwidget, linedit, rightcorner, leftcorner, layout](QWebEngineFullScreenRequest request) {
            request.accept();

            if (request.toggleOn()) {
                m_wasMaximized = isMaximized();

                tabwidget->tabBar()->hide();
                rightcorner->hide();
                leftcorner->hide();
                linedit->hide();
                layout->setContentsMargins(0, 0, 0, 0);

                showFullScreen();
            } else {
                tabwidget->tabBar()->show();
                rightcorner->show();
                leftcorner->show();
                linedit->show();
                layout->setContentsMargins(9, 9, 9, 9);

                if (m_wasMaximized) showMaximized();
                else showNormal();
            }

        });

        connect(view, &QWebEngineView::titleChanged, this, [tabwidget, view]() {
            updateTabTitle(tabwidget, view);
        });

        connect(view, &QWebEngineView::urlChanged, this,
        [this, tabwidget, star, view, linedit, updateUrlBarStyle](const QUrl &u) {
            if (tabwidget->currentWidget() != view) {
                return;
            }
            linedit->setText(u.toString());
            updateUrlBarStyle(u);
            star->setText(m_db.bookmarkExists(u.toString()) ? "🌟" : "⭐");
        });

        connect(view, &QWebEngineView::loadFinished, this, [this, view](bool ok) {
            if (!ok) return;
            view->setZoomFactor(m_db.loadzoom(view->url().host()));
            const QString pageUrl = view->url().toString();
            if (pageUrl.isEmpty() || pageUrl == "about:blank") return;
            if (view->property("wasDiscarded").toBool()) {
                view->setProperty("wasDiscarded", false);
                return;
            }
            if (currentsavehistorystate && !view->property("private").toBool()) {
                m_db.addurl(view->title(), pageUrl);
            }
        });

        connect(view, &QWebEngineView::loadStarted, this, [tabwidget, view, progress] () {
            if (tabwidget->currentWidget() == view) {
                progress->setValue(0);
                progress->show();
            }
        });

        connect(view, &QWebEngineView::loadProgress, this, [tabwidget, view, progress] (int p) {
            if (tabwidget->currentWidget() == view) {
                progress->setValue(p);
                progress->show();
            }
        });

        connect(view, &QWebEngineView::loadFinished, this, [tabwidget, view, progress] (bool) {
            if (tabwidget->currentWidget() == view) {
                QTimer::singleShot(150, progress, &QWidget::hide);
            }
        });

        const int index = tabwidget->addTab(view, "Loading...");

        auto *closeWrap = new QWidget;
        auto *wrapLayout = new QHBoxLayout(closeWrap);
        wrapLayout->setContentsMargins(4, 0, 10, 0);
        wrapLayout->setSpacing(0);

        auto *closeBtn = new QToolButton;
        closeBtn->setObjectName("tabClose");
        closeBtn->setText("✕");
        closeBtn->setFixedSize(18, 18);
        closeBtn->setCursor(Qt::ArrowCursor);
        connect(closeBtn, &QToolButton::clicked, this, [tabwidget, view]() {
            const int i = tabwidget->indexOf(view);
            if (i != -1) emit tabwidget->tabCloseRequested(i);
        });

        wrapLayout->addWidget(closeBtn);
        tabwidget->tabBar()->setTabButton(index, QTabBar::RightSide, closeWrap);

        tabwidget->setCurrentIndex(index);
        if (!url.isEmpty())
            view->setUrl(url);
        return view;
    };

    for (int id = 1; id <= 9; ++id) {
        auto *shortcut = new QShortcut(
            QKeySequence(Qt::CTRL | Qt::SHIFT | static_cast<Qt::Key>(Qt::Key_0 + id)), this);

        connect(shortcut, &QShortcut::activated, this, [this, id]() {
            const QString url = m_db.getHotkeyURLByID(id);
            if (url.isEmpty()) return;
            openUrl(QUrl(url));
        });
    }

    connect(newtabshortcut, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab)(QUrl(currentsearchengine));
    });

    connect(hotkeyshortcut, &QShortcut::activated, this, [this]() {
        if (currenthotkeyurl != "empty") {
            if (currenthotkeyurl.contains("http://") || currenthotkeyurl.contains("https://")) {
                m_openUrl(QUrl(currenthotkeyurl));
            } else {
                currenthotkeyurl = "https://" + currenthotkeyurl;
                m_openUrl(QUrl(currenthotkeyurl));
            }
        } else {
            m_openUrl(QUrl(currentsearchengine));
        }
    });

    m_openUrl = [addNewTab, closesettings](const QUrl &u) {
        (*addNewTab)(u);
        closesettings->click();
    };

    connect(star, &QToolButton::clicked, this, [this, star, tabwidget]() {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (!v) return;
        const QString url = v->url().toString();
        if (url.isEmpty() || url == "about:blank") return;
        if (m_db.bookmarkExists(url)) {
            m_db.deletebookmarks(url);
            star->setText("⭐");
        } else {
            m_db.addbookmark(v->title(), url);
            star->setText("🌟");
        }
    });

    connect(addorremovebookmark, &QShortcut::activated, this, [this, star, tabwidget]() {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (!v) return;
        const QString url = v->url().toString();
        if (url.isEmpty() || url == "about:blank") return;
        if (m_db.bookmarkExists(url)) {
            m_db.deletebookmarks(url);
            star->setText("⭐");
        } else {
            m_db.addbookmark(v->title(), url);
            star->setText("🌟");
        }
    });



    connect(tabwidget, &QTabWidget::tabCloseRequested, this, [this, addNewTab, tabwidget](int index) {
        QWidget *w = tabwidget->widget(index);
        if (!w) return;
        if (w->property("pinned").toBool()) return;
        tabwidget->removeTab(index);
        w->deleteLater();
        disableclosestate = m_db.loaddisableclosestate();
        if (tabwidget->count() == 0 && !disableclose && !disableclosestate) {
            close();
        } else if (tabwidget->count() == 0) {
            (*addNewTab)(QUrl(currentsearchengine));
        }
    });

    connect(closetab, &QShortcut::activated, this, [tabwidget]() {
        if (!tabwidget->isVisible()) return;
        const int i = tabwidget->currentIndex();
        if (i != -1)
            emit tabwidget->tabCloseRequested(i);
    });

    connect(closetab2, &QShortcut::activated, this, [tabwidget]() {
        if (!tabwidget->isVisible()) return;
        const int i = tabwidget->currentIndex();
        if (i != -1)
            emit tabwidget->tabCloseRequested(i);
    });

    connect(mutesound, &QToolButton::clicked, this, [mutesound, tabwidget]() {
        auto *currentview = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (currentview && currentview->page()) {
            bool newmutestate = !currentview->page()->isAudioMuted();
            currentview->page()->setAudioMuted(newmutestate);
            mutesound->setText(newmutestate ? "🔇" : "🔊");
        }
    });

    connect(muteshortcut, &QShortcut::activated, this, [mutesound]() {
        mutesound->click();
    });

    connect(searchengine, &QLineEdit::returnPressed, this, [this, searchengine]() {
        text = searchengine->text().trimmed();
        if (text.isEmpty()) return;
        if (text.contains("https://")) {
            currentsearchengine = text;
        } else if (text.contains("http://")) {
            currentsearchengine = text;
        } else {
            currentsearchengine = "https://" + text;
        }
        m_db.savesearchengine(currentsearchengine);
    });

    connect(hotkeyurledit, &QLineEdit::returnPressed, this, [this, hotkeyurledit]() {
        text2 = hotkeyurledit->text().trimmed();
        if (text2.isEmpty()) {
            m_db.savehotkey("empty");
            currenthotkeyurl = "empty";
        } else {
            m_db.savehotkey(text2);
            currenthotkeyurl = text2;
        }
    });

    connect(getforandroid, &QToolButton::clicked, this, [closesettings, addNewTab]() {
        closesettings->click();
        (*addNewTab)(QUrl("https://github.com/Joshi7479/Porta-Browser"));
    });

    connect(historybutton, &QToolButton::clicked, this, [this, darkmode, lightmode, resetadblockcount, tabwidget, progress, shortcuts, enableadblockerbutton, disabletabrestoring, linedit, visitmeongithub, savehistorybutton, closesettings, deletehistory, searchengine, invertlayoutbutton, resetallcookies, disableclosebutton, closebookmarks, hotkeyurledit, settingsBar, historyScroll]() {
        visitmeongithub->hide();
        savehistorybutton->show();
        enableadblockerbutton->hide();
        deletehistory->show();
        tabwidget->hide();
        linedit->hide();
        closesettings->show();
        settingsBar->show();
        resetallcookies->hide();
        closebookmarks->hide();
        disableclosebutton->hide();
        searchengine->hide();
        shortcuts->hide();
        historyScroll->show();
        hotkeyurledit->hide();
        invertlayoutbutton->hide();
        disabletabrestoring->hide();
        refreshHistory();
        resetadblockcount->hide();
        darkmode->hide();
        lightmode->hide();
        progress->hide();
    });

    connect(settingsbutton, &QToolButton::clicked, this, [this, getforandroid, lightmode, adblockcount, darkmode, adblockdescription, color, colornumber,invertlayoutdescription ,disableclosedescription ,disabletabrestoringdescription , tabwidget, shortcuts, progress, enableadblockerbutton, disabletabrestoring, linedit, visitmeongithub, savehistorybutton, closesettings, deletehistory, searchengine, invertlayoutbutton, resetallcookies, disableclosebutton, closebookmarks, hotkeyurledit, settingsBar, historyScroll]() {
        visitmeongithub->show();
        getforandroid->show();
        darkmode->show();
        lightmode->show();
        color->show();
        colornumber->show();
        savehistorybutton->hide();
        enableadblockerbutton->show();
        deletehistory->hide();
        tabwidget->hide();
        linedit->hide();
        closesettings->show();
        settingsBar->show();
        resetallcookies->show();
        closebookmarks->hide();
        disableclosebutton->show();
        searchengine->show();
        historyScroll->hide();
        hotkeyurledit->show();
        invertlayoutbutton->show();
        disabletabrestoring->show();
        refreshHistory();
        progress->hide();
        shortcuts->show();
        adblockdescription->show();
        invertlayoutdescription->show();
        disabletabrestoringdescription->show();
        disableclosedescription->show();
        adblockcount->setText(tr("Blocked ad & tracker requests: %1").arg(totalBlocked()));
        adblockcount->show();
    });

    connect(bookmarkbutton, &QToolButton::clicked, this, [this, disabletabrestoring, darkmode, lightmode, resetadblockcount, restartnow, enableadblockerbutton, tabwidget, savehistorybutton, visitmeongithub, deletehistory, invertlayoutbutton, closebookmarks, disableclosebutton, resetallcookies, linedit, closesettings, settingsBar, bookmarkContent, bookmarkscroll]() {
        visitmeongithub->hide();
        restartnow->hide();
        resetadblockcount->hide();
        savehistorybutton->hide();
        enableadblockerbutton->hide();
        tabwidget->hide();
        deletehistory->hide();
        linedit->hide();
        bookmarkContent->show();
        settingsBar->show();
        closesettings->hide();
        resetallcookies->hide();
        disableclosebutton->hide();
        invertlayoutbutton->hide();
        bookmarkscroll->show();
        refreshBookmarks();
        closebookmarks->show();
        disabletabrestoring->hide();
        darkmode->hide();
        lightmode->hide();
    });

    connect(tab1, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(0);
    });

    connect(tab2, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(1);
    });

    connect(tab3, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(2);
    });

    connect(tab4, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(3);
    });

    connect(tab5, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(4);
    });

    connect(tab6, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(5);
    });

    connect(tab7, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(6);
    });

    connect(tab8, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(7);
    });

    connect(newesttab, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(tabwidget->count() - 1);
    });

    connect(lasttab, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(tabwidget->currentIndex() - 1);
    });

    connect(nexttab, &QShortcut::activated, this, [tabwidget]() {
        tabwidget->setCurrentIndex(tabwidget->currentIndex() + 1);
    });

    connect(deletehistory, &QToolButton::clicked, this, [this]() {
        m_db.deleteallhistory();
        refreshHistory();
    });

    connect(deletehistoryshortcut, &QShortcut::activated, this, [this]() {
        m_db.deleteallhistory();
        refreshHistory();
    });

    connect(closebookmarks, &QToolButton::clicked, this, [tabwidget, closebookmarks, disableclosebutton, resetallcookies, linedit, closesettings, settingsBar, bookmarkContent, bookmarkscroll]() {
        tabwidget->show();
        linedit->show();
        bookmarkContent->hide();
        settingsBar->hide();
        closesettings->show();
        resetallcookies->show();
        bookmarkscroll->hide();
        closebookmarks->hide();
        disableclosebutton->hide();
    });

    connect(closesettings, &QToolButton::clicked, this,
            [this, searchengine, lightmode, getforandroid, darkmode, restartnow, adblockcount, hotkeybutton, color, colornumber, shortcuts, closesettings, adblockdescription ,invertlayoutdescription ,disableclosedescription ,disabletabrestoringdescription , enableadblockerbutton, disabletabrestoring, invertlayoutbutton, disableclosebutton, rightcorner, leftcorner, tabwidget, linedit, hotkeyurledit, settingsBar, bookmarkscroll, historyScroll]() {
                darkmode->show();
                getforandroid->hide();
                lightmode->show();
                adblockcount->hide();
                searchengine->hide();
                restartnow->hide();
                closesettings->hide();
                historyScroll->hide();
                settingsBar->hide();
                tabwidget->show();
                linedit->show();
                hotkeyurledit->hide();
                bookmarkscroll->hide();
                enableadblockerbutton->hide();
                disabletabrestoring->hide();
                invertlayoutbutton->hide();
                shortcuts->hide();
                disableclosebutton->hide();
                adblockdescription->hide();
                invertlayoutdescription->hide();
                disabletabrestoringdescription->hide();
                disableclosedescription->hide();
                color->hide();
                colornumber->hide();
                currenthotkeyurl = hotkeyurledit->text();
                m_db.savehotkey(currenthotkeyurl);
                if (currenthotkeyurl == "empty") {
                    hotkeybutton->hide();
                } else {
                    hotkeybutton->show();
                }
                tabwidget->setCornerWidget(nullptr, Qt::TopLeftCorner);
                tabwidget->setCornerWidget(nullptr, Qt::TopRightCorner);

                if (invertlayout) {
                    tabwidget->setCornerWidget(rightcorner, Qt::TopLeftCorner);
                    tabwidget->setCornerWidget(leftcorner,  Qt::TopRightCorner);
                } else {
                    tabwidget->setCornerWidget(rightcorner, Qt::TopRightCorner);
                    tabwidget->setCornerWidget(leftcorner,  Qt::TopLeftCorner);
                }
                rightcorner->show();
                leftcorner->show();

                text = searchengine->text().trimmed();
                if (text.isEmpty()) return;
                if (text.contains("http://")) {
                    m_db.savesearchengine(text);
                } else if (text.contains("https://")) {
                    m_db.savesearchengine(text);
                } else {
                    m_db.savesearchengine("https://" + text);
                    text = "https://" + text;
                }

                currentsearchengine = text;

                text2 = hotkeyurledit->text().trimmed();
                if (text2.isEmpty()) return;
                if (text2.contains("http://")) {
                    m_db.savehotkey(text2);
                } else if (text2.contains("https://")) {
                    m_db.savehotkey(text2);
                } else {
                    m_db.savehotkey("https://" + text2);
                    text2 = "https://" + text2;
                }

                currenthotkeyurl = text2;
    });

    connect(closeshortcut, &QShortcut::activated, this, [settingsBar, closesettings , closebookmarks]() {
        if (settingsBar->isVisible()) {
            closesettings->click();
        } else if (closebookmarks->isVisible()) {
            closebookmarks->click();
        }
    });

    connect(visitmeongithub, &QToolButton::clicked, this, [this]() {
        checkForUpdates(true);
    });

    connect(closeall, &QToolButton::clicked, this, [this, tabwidget, addNewTab]() {
        disableclose = true;
        while (tabwidget->count() > 0) {
            QWidget *w = tabwidget->widget(0);
            tabwidget->removeTab(0);
            w->deleteLater();
        }
        (*addNewTab)(QUrl(currentsearchengine));
        disableclose = false;
    });

    connect(hotkeybutton, &QToolButton::clicked, this, [this] {
        if (currenthotkeyurl != "empty") {
            if (currenthotkeyurl.contains("http://") || currenthotkeyurl.contains("https://")) {
                m_openUrl(QUrl(currenthotkeyurl));
            } else {
                currenthotkeyurl = "https://" + currenthotkeyurl;
                m_openUrl(QUrl(currenthotkeyurl));
            }
        }
    });

    connect(newtab, &QToolButton::clicked, this, [this, addNewTab]() {
        (*addNewTab)(QUrl(currentsearchengine));
    });

    connect(restartnow, &QToolButton::clicked, this, []() {
        QProcess::startDetached(QApplication::applicationFilePath(), QStringList());
        QApplication::quit();
    });

    if (entries.isEmpty() || disabletabrestoringstate) {
        (*addNewTab)(QUrl(currentsearchengine));
    } else {
        for (const LastTabs &t : entries) {
            (*addNewTab)(QUrl(t.url));
        }
    }

    auto zoom = [this, tabwidget](double delta) {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (!v) return;
        const double f = delta == 0 ? 1.0 : qBound(0.25, v->zoomFactor() + delta, 5.0);
        v->setZoomFactor(f);
        if (!v->url().host().isEmpty() && !v->property("private").toBool())
            m_db.savezoom(v->url().host(), f);
    };

    connect(zoomIn, &QShortcut::activated, this, [zoom] { zoom(0.1); });
    connect(zoomOut, &QShortcut::activated, this, [zoom] { zoom(-0.1); });
    connect(zoomIn2, &QShortcut::activated, this, [zoom] { zoom(0.1); });
    connect(zoomOut2, &QShortcut::activated, this, [zoom] { zoom(-0.1); });
    connect(zoomReset, &QShortcut::activated, this, [zoom] { zoom(0); });

    connect(bar, &QWidget::customContextMenuRequested, this, [bar, tabwidget, addNewTab, nextPrivate](const QPoint &pos) {
        const int i = bar->tabAt(pos);
        auto *view = qobject_cast<QWebEngineView *>(tabwidget->widget(i));
        if (!view) return;
        const bool pinned = view->property("pinned").toBool();

        QMenu menu;
        QAction *dup = menu.addAction("Duplicate");
        QAction *pin = menu.addAction(pinned ? "Release" : "Pin");
        QAction *chosen = menu.exec(bar->mapToGlobal(pos));

        if (chosen == dup) {
            QByteArray data;
            QDataStream out(&data, QIODevice::WriteOnly);
            out << *view->history();

            *nextPrivate = view->property("private").toBool();
            auto *copy = (*addNewTab)(QUrl());

            QDataStream in(data);
            in >> *copy->history();
        } else if (chosen == pin) {
            int pinnedCount = 0;
            for (int k = 0; k < tabwidget->count(); ++k)
                pinnedCount += tabwidget->widget(k)->property("pinned").toBool();

            view->setProperty("pinned", !pinned);
            const int target = pinned ? pinnedCount - 1 : pinnedCount;
            bar->moveTab(i, target);

            if (auto *btn = bar->tabButton(target, QTabBar::RightSide))
                btn->setVisible(pinned);
            updateTabTitle(tabwidget, view);
        }
    });

    connect(devShortcut, &QShortcut::activated, this, [this, tabwidget]() {
        auto *v = qobject_cast<QWebEngineView *>(tabwidget->currentWidget());
        if (!v) return;

        if (auto *existing = v->page()->devToolsPage()) {
            if (auto *w = QWebEngineView::forPage(existing)) { w->raise(); w->activateWindow(); }
            return;
        }

        auto *dev = new QWebEngineView(this);
        dev->setWindowFlag(Qt::Window);
        dev->setAttribute(Qt::WA_DeleteOnClose);
        dev->setPage(new QWebEnginePage(dev));
        v->page()->setDevToolsPage(dev->page());
        connect(v, &QObject::destroyed, dev, &QWidget::close);
        dev->resize(900, 600);
        dev->show();
    });

    connect(privateShortcut, &QShortcut::activated, this, [this, nextPrivate]() {
        *nextPrivate = true;
        openUrl(QUrl(currentsearchengine));
    });

    auto *sleepTimer = new QTimer(this);
    connect(sleepTimer, &QTimer::timeout, this, [tabwidget]() {
        constexpr qint64 limit = 10 * 60 * 1000;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();

        for (int i = 0; i < tabwidget->count(); ++i) {
            auto *v = qobject_cast<QWebEngineView *>(tabwidget->widget(i));
            if (!v) continue;
            if (v == tabwidget->currentWidget() || !v->property("lastUsed").isValid()) {
                v->setProperty("lastUsed", now);
                continue;
            }

            auto *page = v->page();
            if (now - v->property("lastUsed").toLongLong() < limit) continue;
            if (v->property("pinned").toBool()) continue;
            if (page->lifecycleState() == QWebEnginePage::LifecycleState::Discarded) continue;
            if (page->recentlyAudible()) continue;
            if (page->recommendedState() == QWebEnginePage::LifecycleState::Active) continue;

            v->setProperty("wasDiscarded", true);
            page->setLifecycleState(QWebEnginePage::LifecycleState::Discarded);
        }
    });
    sleepTimer->start(60 * 1000);
}

MainWindow::~MainWindow()
{
    delete centralWidget();
}


bool MainWindow::eventFilter(QObject *obj, QEvent *event) {
    if (event->type() == QEvent::MouseButtonRelease) {
        if (auto *edit = qobject_cast<QLineEdit *>(obj)) {
            if (!edit->hasSelectedText())
                QTimer::singleShot(0, edit, &QLineEdit::selectAll);
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    m_db.deletealllasttabs();

    m_db.saveadblockcount(totalBlocked());

    if (auto *tabs = findChild<QTabWidget *>()) {
        for (int i = 0; i < tabs->count(); ++i) {
            auto *v = qobject_cast<QWebEngineView *>(tabs->widget(i));
            if (!v || v->property("private").toBool()) continue;
            const QString url = v->url().toString();
            if (url.isEmpty() || url == "about:blank") continue;
            m_db.addlasturl(v->title(), url);
        }
    }

    QMainWindow::closeEvent(event);
}

void MainWindow::refreshHistory()
{
    while (QLayoutItem *item = m_historyLayout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }

    const QList<HistoryEntry> entries = m_db.loadhistory();
    for (const HistoryEntry &e : entries) {
        auto *row = new QWidget;
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);

        const QString shown = e.name.isEmpty() ? e.url
                                               : QString("%1 – %2").arg(e.name, e.url);
        auto *linkBtn = new ElidedButton(shown);
        auto *sethotkeybutton = new QPushButton("Set as hotkey");
        auto *deleteBtn = new QPushButton("X");

        rowLayout->addWidget(linkBtn, 1);
        rowLayout->addWidget(sethotkeybutton);
        rowLayout->addWidget(deleteBtn);

        const int id = e.id;
        const QString url = e.url;

        connect(linkBtn, &QPushButton::clicked, this, [this, url]() {
            if (m_openUrl) m_openUrl(QUrl(url));
        });

        connect(sethotkeybutton, &QPushButton::clicked, this, [this, url]() {
            m_db.savehotkey(url);
            currenthotkeyurl = url;
        });

        connect(deleteBtn, &QPushButton::clicked, this, [this, id]() {
            if (m_db.deletehistory(id))
                refreshHistory();
        });

        m_historyLayout->addWidget(row);
    }
    m_historyLayout->addStretch();
}

void MainWindow::openUrl(const QUrl &url)
{
    if (m_openUrl && url.isValid())
        m_openUrl(url);
}

void MainWindow::saveCurrentPage()
{
    auto *tabs = findChild<QTabWidget *>();
    if (!tabs) return;
    auto *view = qobject_cast<QWebEngineView *>(tabs->currentWidget());
    if (!view) return;

    const QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Save Page to"),
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
        tr("Web pages (*.html *.htm *.mhtml)"));
    if (filePath.isEmpty()) return;

    if (filePath.endsWith(".mhtml", Qt::CaseInsensitive)) {
        view->page()->save(filePath, QWebEngineDownloadRequest::MimeHtmlSaveFormat);
    } else {
        view->page()->save(filePath, QWebEngineDownloadRequest::CompleteHtmlSaveFormat);
    }
}

void MainWindow::refreshBookmarks()
{
    while (QLayoutItem *item = m_bookmarkLayout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }

    const QList<bookmarks> entries = m_db.loadbookmarks();
    for (const bookmarks &e : entries) {
        auto *row = new QWidget;
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);

        const QString shown = e.name.isEmpty() ? e.url
                                               : QString("%1 – %2").arg(e.name, e.url);
        auto *linkBtn = new ElidedButton(shown);
        auto *sethotkeybutton = new QPushButton("Set as hotkey");
        auto *setashotkeywithid = new QLineEdit();
        auto *deleteBtn = new QPushButton("X");

        setashotkeywithid->setPlaceholderText("Set as shortcut");

        rowLayout->addWidget(linkBtn, 1);
        rowLayout->addWidget(setashotkeywithid);
        rowLayout->addWidget(sethotkeybutton);
        rowLayout->addWidget(deleteBtn);

        const QString url = e.url;

        const int savedId = m_db.getHotkeybyUrl(e.url);
        if (savedId > 0)
            setashotkeywithid->setText(QString::number(savedId));

        connect(linkBtn, &QPushButton::clicked, this, [this, url]() {
            if (m_openUrl) m_openUrl(QUrl(url));
        });

        connect(setashotkeywithid, &QLineEdit::textChanged, this, [this, setashotkeywithid, url]() {
            if (setashotkeywithid->text().isEmpty()) {
                m_db.deleteshortcut(url);
                return;
            }
            auto hotkeyidinput = setashotkeywithid->text();
            bool isInt = false;
            int hotkeyid = hotkeyidinput.toInt(&isInt);
            if (isInt) {
                if (hotkeyid > 9 || hotkeyid < 1) {
                    setashotkeywithid->setPlaceholderText("Only 1-9!");
                    setashotkeywithid->setText("");
                } else {
                    m_db.addHotkeyWithID(setashotkeywithid->text().toInt(), url);
                }
            } else {
                setashotkeywithid->setPlaceholderText("Expected int (1-9)");
                setashotkeywithid->setText("");
            }
        });

        connect(sethotkeybutton, &QPushButton::clicked, this, [this, url]() {
            m_db.savehotkey(url);
            currenthotkeyurl = url;
        });

        connect(deleteBtn, &QPushButton::clicked, this, [this, url]() {
            if (m_db.deletebookmarks(url))
                refreshBookmarks();
        });

        m_bookmarkLayout->addWidget(row);
    }
    m_bookmarkLayout->addStretch();
}
void MainWindow::checkForUpdates(bool manual)
{
    auto *manager = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl("https://api.github.com/repos/Joshi7479/Porta-Browser-Desktop/releases/latest"));
    request.setHeader(QNetworkRequest::UserAgentHeader, "Porta-Browser");
    request.setTransferTimeout(10000);

    QNetworkReply *reply = manager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, manager, manual]() {
        manager->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            if (manual)
                QMessageBox::warning(this, "Update", "Failed to check for Updates: " + reply->errorString());
            return;
        }

        const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
        QString tag = release.value("tag_name").toString();
        if (tag.startsWith('V', Qt::CaseInsensitive))
            tag.remove(0, 1);

        const QVersionNumber latest = QVersionNumber::fromString(tag);
        const QVersionNumber current(0, 3);

        if (latest.isNull()) {
            if (manual)
                QMessageBox::warning(this, "Update", "Failed to fetch updates.");
        } else if (latest > current) {
            if (QMessageBox::question(this, "Update",
                    "An Update is available: " + tag + "\nOpen release Page?") == QMessageBox::Yes)
                openUrl(QUrl(release.value("html_url").toString()));
        } else if (manual) {
            QMessageBox::information(this, "Update", "This is the newest Version.");
        }
    });
}

