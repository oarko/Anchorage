// SPDX-License-Identifier: GPL-3.0-or-later
#include "loginmountdialog.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

using namespace anchorage;

namespace
{
QLabel *note(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    l->setForegroundRole(QPalette::PlaceholderText);
    return l;
}
} // namespace

LoginMountDialog::LoginMountDialog(const login::Request &request,
                                   bool editing,
                                   const Caller &me,
                                   const QList<mounts::Mount> &mounts,
                                   const QString &mediaBase,
                                   QWidget *parent)
    : QDialog(parent)
    , m_base(request)
    , m_me(me)
    , m_mounts(mounts)
    , m_mediaBase(mediaBase)
    , m_editing(editing)
{
    setObjectName(QStringLiteral("loginMount"));
    setWindowTitle(i18n("Mount at Login"));
    const bool smb = request.protocol == login::Protocol::Smb;
    auto *v = new QVBoxLayout(this);
    const QString name = request.share.section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
    auto *what = new QLabel(i18n("<b>%1</b> on %2 (%3), mounted for you every time you log in.", name.toHtmlEscaped(), request.server.toHtmlEscaped(),
                                 smb ? QStringLiteral("SMB") : QStringLiteral("NFS")),
                            this);
    what->setWordWrap(true);
    v->addWidget(what);

    auto *form = new QFormLayout;
    const QString mine = mediaBase + QLatin1Char('/') + me.name + QLatin1Char('/');
    m_inMedia = new QRadioButton(i18n("With your drives, in %1", mine), this);
    m_inMedia->setObjectName(QStringLiteral("loginMount.inMedia"));
    m_name = new QLineEdit(this);
    m_name->setObjectName(QStringLiteral("loginMount.name"));
    m_inHome = new QRadioButton(i18n("In a folder of yours:"), this);
    m_inHome->setObjectName(QStringLiteral("loginMount.inHome"));
    m_homeFolder = new QLineEdit(this);
    m_homeFolder->setObjectName(QStringLiteral("loginMount.homeFolder"));
    m_homeFolder->setPlaceholderText(me.home + QStringLiteral("/NAS/") + name);
    auto *browse = new QPushButton(QIcon::fromTheme(QStringLiteral("document-open-folder")), i18n("Browse…"), this);
    auto *homeRow = new QHBoxLayout;
    homeRow->addWidget(m_homeFolder, 1);
    homeRow->addWidget(browse);
    auto *where = new QVBoxLayout;
    where->addWidget(m_inMedia);
    where->addWidget(m_name);
    where->addWidget(m_inHome);
    where->addLayout(homeRow);
    where->addWidget(note(i18n("A folder of yours must exist and be empty; Dolphin's Devices list shows shares in the first place."), this));
    form->addRow(i18n("Where:"), where);
    if (request.folder.startsWith(mine) && !request.folder.mid(mine.size()).contains(QLatin1Char('/'))) {
        m_inMedia->setChecked(true);
        m_name->setText(request.folder.mid(mine.size()));
    } else if (!request.folder.isEmpty() && !request.folder.startsWith(QLatin1String("/mnt/"))) {
        m_inHome->setChecked(true);
        m_homeFolder->setText(request.folder);
        m_name->setText(name);
    } else {
        m_inMedia->setChecked(true);
        m_name->setText(name);
    }
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString start = m_homeFolder->text().isEmpty() ? m_me.home : m_homeFolder->text();
        const QString dir = QFileDialog::getExistingDirectory(this, i18n("Choose an Empty Folder"), start);
        if (!dir.isEmpty()) {
            m_homeFolder->setText(QDir::cleanPath(dir));
            m_inHome->setChecked(true);
        }
    });

    m_readOnly = new QCheckBox(i18n("Read-only"), this);
    m_readOnly->setObjectName(QStringLiteral("loginMount.readOnly"));
    m_readOnly->setChecked(request.readOnly);
    form->addRow(QString(), m_readOnly);
    if (!smb) {
        form->addRow(QString(), note(i18n("Read-only NFS shares give up after about a minute when the server is gone, instead of waiting for it."), this));
    }
    m_version = new QComboBox(this);
    m_version->setObjectName(QStringLiteral("loginMount.version"));
    m_version->addItem(i18n("Automatic (recommended)"), QString());
    for (const QString &ver : smb ? login::smbVersions() : login::nfsVersions()) {
        m_version->addItem(ver, ver);
    }
    m_version->setCurrentIndex(std::max(0, m_version->findData(request.version)));
    form->addRow(smb ? i18n("SMB version:") : i18n("NFS version:"), m_version);

    if (smb && !request.user.isEmpty()) {
        m_password = new QLineEdit(this);
        m_password->setObjectName(QStringLiteral("loginMount.password"));
        m_password->setEchoMode(QLineEdit::Password);
        m_password->setText(request.password);
        if (editing) {
            m_password->setPlaceholderText(i18n("Unchanged"));
        }
        form->addRow(i18n("Password for %1:", request.user), m_password);
        form->addRow(QString(), note(i18n("Kept in your wallet (KWallet), never in a file."), this));
    } else if (smb) {
        form->addRow(QString(), note(i18n("As a guest, without a password."), this));
    }
    v->addLayout(form);

    m_error = new QLabel(this);
    m_error->setObjectName(QStringLiteral("loginMount.error"));
    m_error->setWordWrap(true);
    QPalette p = m_error->palette();
    p.setColor(QPalette::WindowText, QColor(0xda, 0x44, 0x53));
    m_error->setPalette(p);
    v->addWidget(m_error);
    v->addStretch(1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(editing ? i18n("Save") : i18n("Mount at Login"));
    connect(buttons, &QDialogButtonBox::accepted, this, &LoginMountDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(buttons);

    for (QLineEdit *e : {m_name, m_homeFolder}) {
        connect(e, &QLineEdit::textChanged, this, &LoginMountDialog::update);
    }
    connect(m_inMedia, &QRadioButton::toggled, this, &LoginMountDialog::update);
    update();
    // Word-wrapped notes need their height worked out for the final width.
    setMinimumWidth(560);
    adjustSize();
    resize(560, std::max(height(), heightForWidth(560)));
}

login::Request LoginMountDialog::request() const
{
    login::Request r = m_base;
    r.folder = m_inMedia->isChecked() ? m_mediaBase + QLatin1Char('/') + m_me.name + QLatin1Char('/') + m_name->text().trimmed()
                                      : QDir::cleanPath(m_homeFolder->text().trimmed());
    r.readOnly = m_readOnly->isChecked();
    r.version = m_version->currentData().toString();
    r.password = m_password ? m_password->text() : QString();
    return r;
}

bool LoginMountDialog::passwordTyped() const
{
    return m_password && !m_password->text().isEmpty();
}

void LoginMountDialog::update()
{
    m_name->setEnabled(m_inMedia->isChecked());
    m_homeFolder->setEnabled(m_inHome->isChecked());
    m_error->clear();
}

void LoginMountDialog::accept()
{
    login::Request r = request();
    QList<mounts::Mount> others = m_mounts;
    if (m_editing) {
        // Its own folder is mounted by itself: not "already mounted".
        others.erase(std::remove_if(others.begin(), others.end(),
                                    [&](const mounts::Mount &m) {
                                        return m.target == m_base.folder;
                                    }),
                     others.end());
    }
    if (r.password.isEmpty() && m_editing && !r.user.isEmpty()) {
        r.password = QStringLiteral("unchanged"); // the saved one is used; only checked here
    }
    const login::Plan plan = login::planMount(r, m_me, others, login::mediaBases());
    QStringList errors = plan.errors;
    if (plan.ok() && plan.place == login::Place::Home && r.folder != m_base.folder) {
        const QDir dir(r.folder);
        if (!dir.exists()) {
            errors.append(i18n("%1 doesn't exist. Create the folder first, or choose another.", r.folder));
        } else if (!dir.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
            errors.append(i18n("%1 isn't empty: mounting there would hide its files.", r.folder));
        }
    }
    if (m_password && !m_editing && m_password->text().isEmpty()) {
        errors.append(i18n("Type the password for %1.", r.user));
    }
    if (!errors.isEmpty()) {
        m_error->setText(errors.join(QLatin1Char('\n')));
        return;
    }
    QDialog::accept();
}
