// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "caller.h"
#include "loginmount.h"
#include "mounts.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QRadioButton;

// "Mount at Login" (SPEC §11a): where a share of the person's own goes, read-only or not,
// which version, and (SMB with a user name) the password for their wallet.
class LoginMountDialog : public QDialog
{
    Q_OBJECT

public:
    // `request`: what Connect to Server chose (new), or the saved share (editing; then an
    // empty password field keeps the saved one).
    LoginMountDialog(const anchorage::login::Request &request,
                     bool editing,
                     const anchorage::Caller &me,
                     const QList<anchorage::mounts::Mount> &mounts,
                     const QString &mediaBase,
                     QWidget *parent = nullptr);

    anchorage::login::Request request() const; // with the password typed (may be empty)
    bool passwordTyped() const;

    void accept() override;

private:
    void update();

    anchorage::login::Request m_base;
    anchorage::Caller m_me;
    QList<anchorage::mounts::Mount> m_mounts;
    QString m_mediaBase;
    bool m_editing;
    QRadioButton *m_inMedia;
    QLineEdit *m_name;
    QRadioButton *m_inHome;
    QLineEdit *m_homeFolder;
    QCheckBox *m_readOnly;
    QComboBox *m_version;
    QLineEdit *m_password = nullptr;
    QLabel *m_error;
};
