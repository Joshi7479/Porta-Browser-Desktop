#include "MainWindow.h"

#include <QApplication>
#include <QTimer>
#include <QProcess>
#include <QVBoxLayout>
#include <QHBoxLayout>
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
#include <QTabBar>
#include "adblocker.h"
#include "filterlists.h"
#include <QProgressBar>
#include <QLabel>
#include <QStandardItemModel>
#include <QCompleter>
#include <QAbstractItemView>
#include <QWebEngineFindTextResult>
#include <QDesktopServices>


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
        title.replace("&", "&&"); // sonst wird & als Tastenkürzel gedeutet

        if (view->property("pinned").toBool())
            title = "📌 " + title;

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
            settings()->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
            settings()->setAttribute(QWebEngineSettings::JavascriptCanPaste, true);

            connect(this, &QWebEnginePage::permissionRequested, this,
                    [](const QWebEnginePermission &p) {
                if (p.permissionType() == QWebEnginePermission::PermissionType::ClipboardReadWrite)
                    p.grant();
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
    QDir().mkpath(dir);
    m_profile = new QWebEngineProfile("PortaBrowser", this);
    m_profile->setPersistentStoragePath(dir + "/webdata");
    m_profile->setCachePath(dir + "/cache");
    m_profile->setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies);
    if (!m_db.open(dir + "/browser.db") || !m_db.createTables()) {
        qWarning() << "Internal service: m_db.open or createTables failed!";
    } else {
        currentsearchengine = m_db.loadsearchengine();
        currenthotkeyurl = m_db.loadhotkey();
    }
    curreentadblockerstate = m_db.loadadblockstate();
    if (curreentadblockerstate) {
        auto *blocker = new AdBlocker(m_profile);
        blocker->loadList(dir + "/easylist.txt");
        blocker->loadList(dir + "/easyprivacy.txt");
        blocker->install(m_profile);
        updateFilterLists(dir, this);
        qWarning() << "Adblocker aktiv";
    } else {
        qWarning() << "Adblocker nicht aktiv";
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

    auto *central = new QWidget(this);
    auto *progress = new QProgressBar(central);
    auto *layout = new QVBoxLayout(central);
    auto *searchengine = new QLineEdit(central);
    auto *closesettings = new QToolButton(central);
    auto *linedit = new QLineEdit(central);
    auto *model = new QStandardItemModel(this);
    auto *completer = new QCompleter(model, this);
    auto *findlinedit = new QLineEdit;
    auto *tabwidget = new QTabWidget(central);
    auto *newtab = new QToolButton(tabwidget);
    auto *closeall = new QToolButton(tabwidget);
    auto *menubutton = new QToolButton(tabwidget);
    auto *goback = new QToolButton(tabwidget);
    auto *goforward = new QToolButton(tabwidget);
    auto *reload = new QToolButton(tabwidget);
    auto *rightcorner = new QWidget(tabwidget);
    auto *rightlayout = new QHBoxLayout(rightcorner);
    auto *leftcorner = new QWidget(tabwidget);
    auto *leftlayout = new QHBoxLayout(leftcorner);
    auto *star = new QToolButton(tabwidget);
    auto *bookmarkbutton = new QToolButton(tabwidget);
    auto *disableclosebutton = new QCheckBox("Keep open when closing last tab", central);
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
    auto *visitmeongithub = new QToolButton(central);
    auto *savehistorybutton = new QCheckBox("Enable History" ,central);
    auto *enableadblockerbutton = new QCheckBox("Enable Adblocker" ,central);
    auto *restartnow = new QToolButton(central);
    auto *adblockdescription = new QLabel("Powered by easylist.to\nAds on Youtube may show up short.\nRestart to apply.\n" ,central);
    auto *versionview = new QLabel("Porta-Browser: V0.2", central);
    auto *shortcuts = new QLabel("Shortcuts:\nCTRL + Shift + Your number (Set it in the bookmark-menu): Opens the webside you have chosen.\nCTRL + Shift + H: Delete history\nCTRL + arrow left / right: Go to the previous / next Tab\nCTRL + F: Search on the current page\nESC Close submenus or the search on page function\nCTRL + W / CTRL + F4: Close the current tab\nCTRL + T Opens a new Tab.\nF5 / CTRL + R: Reload\nCTRL + S: Save the current page\nCTRL + 1-8: Opens the tabs 1-8\nCTRL + 9: Brings you to the newest tab\nCTRL + D: Mark / Unmark as bookmark\n\nMade by Joshi7479 in C++ with Qt and QtWebEngine, based on Chromium." ,central);
    auto *hotkeywithiddescription = new QLabel("CTRL + Shift + your number: Call a shortcut.", central);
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
    auto *hotkey1 = new QShortcut(QKeySequence(Qt::Key_1 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey2 = new QShortcut(QKeySequence(Qt::Key_2 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey3 = new QShortcut(QKeySequence(Qt::Key_3 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey4 = new QShortcut(QKeySequence(Qt::Key_4 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey5 = new QShortcut(QKeySequence(Qt::Key_5 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey6 = new QShortcut(QKeySequence(Qt::Key_6 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey7 = new QShortcut(QKeySequence(Qt::Key_7 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey8 = new QShortcut(QKeySequence(Qt::Key_8 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey9 = new QShortcut(QKeySequence(Qt::Key_9 | Qt::SHIFT | Qt::CTRL), this);
    auto *hotkey0 = new QShortcut(QKeySequence(Qt::Key_0 | Qt::SHIFT | Qt::CTRL), this);

    QTabBar *bar = tabwidget->tabBar();
    bar->setContextMenuPolicy(Qt::CustomContextMenu);

    completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    completer->setCompletionRole(Qt::UserRole);
    linedit->setCompleter(completer);

    progress->setRange(0, 100);
    progress->setTextVisible(false);
    progress->setFixedHeight(3);
    progress->setStyleSheet(
        "QProgressBar {border: none; background: transparent; }"
            "QProgressBar::chunk {background: #00F0F0; }");
    progress->hide();
    rightlayout->setContentsMargins(0, 0, 0, 0);
    rightlayout->setSpacing(2);
    rightlayout->addWidget(versionview);
    rightlayout->addWidget(mutesound);
    rightlayout->addWidget(bookmarkbutton);
    rightlayout->addWidget(hotkeybutton);
    rightlayout->addWidget(star);
    rightlayout->addWidget(goback);
    rightlayout->addWidget(reload);
    rightlayout->addWidget(goforward);
    rightlayout->addWidget(menubutton);
    qApp->setStyleSheet(
        "QToolButton { color: #00F0F0; border-color: transparent}"
    );

    leftlayout->addWidget(settingsbutton);
    leftlayout->addWidget(closeall);
    leftlayout->addWidget(newtab);
    leftlayout->setContentsMargins(0, 0, 0, 0);
    leftlayout->setSpacing(2);

    visitmeongithub->setText("Check for Updates");
    bookmarkbutton->setText("📚");
    mutesound->setText("🔊");
    hotkeybutton->setText("⌘");
    star->setText("⭐");
    menubutton->setText("≡");
    closesettings->setText("X");
    closebookmarks->setText("X");
    closeall->setText("X");
    newtab->setText("+");
    goback->setText("<");
    reload->setText("⟳");
    goforward->setText(">");
    restartnow->setText("Restart now to apply");
    deletehistory->setText("Delete the history");
    resetallcookies->setText("Delete all cookies");
    hotkeyurledit->setPlaceholderText("Set hotkey URL || Leave blank to disable");
    prev->setText("▲");
    next->setText("▼");
    closeButton->setText("✕");
    settingsbutton->setText("⚙️");

    tabwidget->setTabsClosable(true);
    tabwidget->setStyleSheet(
        "QTabWidget {border-width::15px; border-color: #000000}");
    tabwidget->setMovable(true);

    searchengine->setPlaceholderText("Search-Engine");
    linedit->setPlaceholderText("URL or search");
    findlinedit->setPlaceholderText("Search here...");

    auto *settingsBar = new QWidget(central);
    settingsBar->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    layout->setSpacing(4);
    auto *settingsBarLayout = new QHBoxLayout(settingsBar);
    settingsBarLayout->setContentsMargins(0, 0, 0, 0);
    settingsBarLayout->setSpacing(2);
    settingsBarLayout->addStretch();
    settingsBarLayout->addWidget(hotkeywithiddescription);
    settingsBarLayout->addWidget(savehistorybutton);
    settingsBarLayout->addWidget(resetallcookies);
    settingsBarLayout->addWidget(deletehistory);
    settingsBarLayout->addWidget(visitmeongithub);
    settingsBarLayout->addWidget(closebookmarks);
    settingsBarLayout->addWidget(closesettings);
    settingsBarLayout->addWidget(restartnow);
    restartnow->setStyleSheet(
        "QToolButton {"
            "background-color: #F00000;"
            "color: #FFFFFF"
            "}");
    auto *historyScroll = new QScrollArea(central);
    historyScroll->setWidgetResizable(true);
    auto *historyContent = new QWidget;
    m_historyLayout = new QVBoxLayout(historyContent);
    historyScroll->setWidget(historyContent);
    historyScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *bookmarkscroll = new QScrollArea(central);
    bookmarkscroll->setWidgetResizable(true);
    auto *bookmarkContent = new QWidget;
    m_bookmarkLayout = new QVBoxLayout(bookmarkContent);
    bookmarkscroll->setWidget(bookmarkContent);
    bookmarkscroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    layout->addWidget(settingsBar);
    layout->addWidget(searchengine);
    layout->addWidget(historyScroll, 1);
    layout->addWidget(bookmarkscroll, 1);
    layout->addWidget(progress);
    layout->addWidget(linedit);
    layout->addWidget(tabwidget, 1);
    layout->addWidget(searchengine);
    layout->addWidget(hotkeyurledit);
    layout->addWidget(enableadblockerbutton);
    layout->addWidget(adblockdescription);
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
    hotkeywithiddescription->hide();

    findLayout->setContentsMargins(0, 0, 0, 0);
    findLayout->setSpacing(2);
    findLayout->addWidget(findlinedit, 1);
    findLayout->addWidget(findResult);
    findLayout->addWidget(prev);
    findLayout->addWidget(next);
    findLayout->addWidget(closeButton);
    layout->insertWidget(layout->indexOf(tabwidget), findBar);
    findBar->hide();
    escShortcut->setContext(Qt::WidgetWithChildrenShortcut);

    bookmarkContent->hide();
    bookmarkscroll->hide();
    settingsBar->hide();
    searchengine->hide();
    hotkeyurledit->hide();
    historyScroll->hide();
    restartnow->hide();
    if (currenthotkeyurl == "empty") {
        hotkeybutton->hide();
    } else {
        hotkeyurledit->setText(currenthotkeyurl);
    }
    curreentadblockerstate = m_db.loadadblockstate();
    enableadblockerbutton->setChecked(curreentadblockerstate);
    currentsavehistorystate = m_db.loadsavehistorystate();
    savehistorybutton->setChecked(currentsavehistorystate);
    invertlayout = m_db.loadinvertlayoutstate();
    invertlayoutbutton->setChecked(invertlayout);
    disabletabrestoringstate = m_db.loaddisablerestorestate();
    disabletabrestoring->setChecked(disabletabrestoringstate);
    disableclosestate = m_db.loaddisableclosestate();
    disableclosebutton->setChecked(disableclosestate);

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
    connect(menubutton, &QToolButton::clicked, this, closeFind);
    connect(bookmarkbutton, &QToolButton::clicked, this, closeFind);

    connect(linedit, &QLineEdit::returnPressed, this, [this, tabwidget, progress, linedit]() {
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
            linedit->setStyleSheet("QLineEdit { background: #F00000; color: white; }");
        else
            linedit->setStyleSheet("");
    };

    connect(m_profile, &QWebEngineProfile::downloadRequested, this, [this](QWebEngineDownloadRequest *download) {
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

        connect(download, &QWebEngineDownloadRequest::receivedBytesChanged, this, [download] {
            qDebug() << download->receivedBytes() << "/" << download->totalBytes();
        });

        connect(download, &QWebEngineDownloadRequest::isFinishedChanged, this, [download] {
            if (download->state() == QWebEngineDownloadRequest::DownloadCompleted)
                qDebug() << "Done:" << download->downloadDirectory() + "/" + download->downloadFileName();
            else if (download->state() == QWebEngineDownloadRequest::DownloadInterrupted)
                qDebug() << "Failed:" << download->interruptReasonString();
        });

        download->accept();
    });

    connect(tabwidget, &QTabWidget::currentChanged, this,
        [this, star, tabwidget, mutesound, linedit, versionview, updateUrlBarStyle](int i) {
        if (auto *v = qobject_cast<QWebEngineView *>(tabwidget->widget(i))) {
            linedit->setText(v->url().toString());
            updateUrlBarStyle(v->url());
            star->setText(m_db.bookmarkExists(v->url().toString()) ? "🌟" : "⭐");
        } else {
            linedit->clear();
            updateUrlBarStyle(QUrl());
            star->setText("⭐");
        }

        if (QUrl(linedit->text()) == QUrl("https://github.com/Joshi7479/Porta-Browser-Desktop/releases")) {
            versionview->show();
        } else {
            versionview->hide();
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

    *addNewTab = [this, tabwidget, versionview, star, progress, linedit, rightcorner, mutesound,
              leftcorner, layout, addNewTab, updateUrlBarStyle]
         (const QUrl &url) -> QWebEngineView * {
        auto *view = new QWebEngineView(tabwidget);

        auto *page = new BrowserPage(m_profile,
            [addNewTab]() -> QWebEnginePage * {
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

        connect(view, &QWebEngineView::loadFinished, this,[this, view] {
            view->setZoomFactor(m_db.loadzoom(view->url().host()));
        });

        connect(view, &QWebEngineView::urlChanged, this,
        [this, tabwidget, versionview, star, view, linedit, updateUrlBarStyle](const QUrl &u) {
            if (tabwidget->currentWidget() != view) {
                return;
            }
            if (view->url() == QUrl("https://github.com/Joshi7479/Porta-Browser-Desktop/releases")) {
                versionview->show();
            } else {
                versionview->hide();
            }
            linedit->setText(u.toString());
            updateUrlBarStyle(u);
            star->setText(m_db.bookmarkExists(u.toString()) ? "🌟" : "⭐");
        });

        connect(view, &QWebEngineView::loadFinished, this, [this, view](bool ok) {
            if (!ok) return;
            const QString pageUrl = view->url().toString();
            if (pageUrl.isEmpty() || pageUrl == "about:blank") return;
            if (currentsavehistorystate) {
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
        tabwidget->setCurrentIndex(index);
        if (!url.isEmpty())
            view->setUrl(url);
        return view;
    };

    connect(hotkey1, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(1));
    });

    connect(hotkey2, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(2));
    });

    connect(hotkey3, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(3));
    });

    connect(hotkey4, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(4));
    });

    connect(hotkey5, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(5));
    });

    connect(hotkey6, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(6));
    });

    connect(hotkey7, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(7));
    });

    connect(hotkey8, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(8));
    });

    connect(hotkey9, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(9));
    });

    connect(hotkey0, &QShortcut::activated, this, [this, addNewTab]() {
        (*addNewTab) (m_db.getHotkeyURLByID(0));
    });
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

    connect(menubutton, &QToolButton::clicked, this, [this, tabwidget, progress, shortcuts, enableadblockerbutton, disabletabrestoring, linedit, visitmeongithub, savehistorybutton, closesettings, deletehistory, searchengine, invertlayoutbutton, resetallcookies, disableclosebutton, closebookmarks, hotkeyurledit, settingsBar, historyScroll]() {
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
        progress->hide();
    });

    connect(settingsbutton, &QToolButton::clicked, this, [this, adblockdescription ,invertlayoutdescription ,disableclosedescription ,disabletabrestoringdescription , tabwidget, shortcuts, progress, enableadblockerbutton, disabletabrestoring, linedit, visitmeongithub, savehistorybutton, closesettings, deletehistory, searchengine, invertlayoutbutton, resetallcookies, disableclosebutton, closebookmarks, hotkeyurledit, settingsBar, historyScroll]() {
        visitmeongithub->show();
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
    });

    connect(bookmarkbutton, &QToolButton::clicked, this, [this, disabletabrestoring, hotkeywithiddescription, restartnow, enableadblockerbutton, tabwidget, savehistorybutton, visitmeongithub, deletehistory, invertlayoutbutton, closebookmarks, disableclosebutton, resetallcookies, linedit, closesettings, settingsBar, bookmarkContent, bookmarkscroll]() {
        visitmeongithub->hide();
        hotkeywithiddescription->show();
        restartnow->hide();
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

    connect(closebookmarks, &QToolButton::clicked, this, [this, tabwidget, hotkeywithiddescription, closebookmarks, disableclosebutton, resetallcookies, linedit, closesettings, settingsBar, bookmarkContent, bookmarkscroll]() {
        tabwidget->show();
        hotkeywithiddescription->hide();
        linedit->show();
        bookmarkContent->hide();
        settingsBar->hide();
        closesettings->show();
        resetallcookies->show();
        disableclosebutton->show();
        bookmarkscroll->hide();
        closebookmarks->hide();
    });

    connect(closesettings, &QToolButton::clicked, this,
            [this, searchengine, restartnow, hotkeybutton, hotkeywithiddescription, shortcuts, closesettings, adblockdescription ,invertlayoutdescription ,disableclosedescription ,disabletabrestoringdescription , enableadblockerbutton, disabletabrestoring, invertlayoutbutton, disableclosebutton, rightcorner, leftcorner, tabwidget, linedit, hotkeyurledit, settingsBar, bookmarkscroll, historyScroll]() {

                hotkeywithiddescription->hide();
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

    connect(visitmeongithub, &QToolButton::clicked, this,
        [closesettings, addNewTab]() {
            (*addNewTab)(QUrl("https://github.com/Joshi7479/Porta-Browser-Desktop/releases"));
            closesettings->click();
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
        if (!v->url().host().isEmpty())
            m_db.savezoom(v->url().host(), f);
    };

    connect(zoomIn, &QShortcut::activated, this, [zoom] { zoom(0.1); });
    connect(zoomOut, &QShortcut::activated, this, [zoom] { zoom(-0.1); });
    connect(zoomIn2, &QShortcut::activated, this, [zoom] { zoom(0.1); });
    connect(zoomOut2, &QShortcut::activated, this, [zoom] { zoom(-0.1); });
    connect(zoomReset, &QShortcut::activated, this, [zoom] { zoom(0); });

    connect(bar, &QWidget::customContextMenuRequested, this, [this, bar, tabwidget, addNewTab](const QPoint &pos) {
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

        const auto side = static_cast<QTabBar::ButtonPosition>(
            bar->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, bar));
        if (auto *btn = bar->tabButton(target, side))
            btn->setVisible(pinned);
        updateTabTitle(tabwidget, view);
    }
});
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

    if (auto *tabs = findChild<QTabWidget *>()) {
        for (int i = 0; i < tabs->count(); ++i) {
            auto *v = qobject_cast<QWebEngineView *>(tabs->widget(i));
            if (!v) continue;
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

        connect(linkBtn, &QPushButton::clicked, this, [this, url]() {
            if (m_openUrl) m_openUrl(QUrl(url));
        });

        connect(setashotkeywithid, &QLineEdit::textChanged, this, [this, setashotkeywithid, url]() {
            if (setashotkeywithid->text().isEmpty()) return;
            auto hotkeyidinput = setashotkeywithid->text();
            bool isInt = false;
            int hotkeyid = hotkeyidinput.toInt(&isInt);
            if (isInt) {
                if (hotkeyid > 9 || hotkeyid < 0) {
                    setashotkeywithid->setPlaceholderText("Only 0-9!");
                    setashotkeywithid->setText("");
                } else {
                    m_db.addHotkeyWithID(setashotkeywithid->text().toInt(), url);
                }
            } else {
                setashotkeywithid->setPlaceholderText("Expected int (1-10)");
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

