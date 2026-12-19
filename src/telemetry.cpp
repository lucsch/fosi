/***************************************************************************
 telemetry.cpp
 -------------------
 copyright            : (C) 2026 Lucien Schreiber
 email                : lucien.schreiber at gmail dot com
 ***************************************************************************/

#include "telemetry.h"

#include <sentry.h>
#include <wx/config.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>

#include "version.h"

namespace Telemetry {

const wxString CONFIG_SECTION = "TELEMETRY";
const wxString CONFIG_SEND_USAGE = "SEND_USAGE_STATISTICS";
const wxString CONFIG_SEND_CRASH = "SEND_CRASH_REPORTS";
const wxString CONFIG_INSTALL_ID = "INSTALLATION_ID";

namespace {

const char* const SENTRY_DSN =
    "https://7ef21540a4d44fdd9c50f64b3e36c536@o4504901722177536.ingest.sentry.io/4504901725519872";

bool s_running = false;           // sentry_init() succeeded
bool s_crash_backend = false;     // started with the crashpad backend

struct Settings {
    bool send_usage = true;
    bool send_crash = true;
};

Settings _read_settings() {
    Settings settings;
    wxConfigBase* config = wxConfigBase::Get(false);
    if (config == nullptr) {
        return settings;
    }
    settings.send_usage = config->ReadBool(CONFIG_SECTION + "/" + CONFIG_SEND_USAGE, true);
    settings.send_crash = config->ReadBool(CONFIG_SECTION + "/" + CONFIG_SEND_CRASH, true);
    return settings;
}

wxString _release_name() {
    wxString release(SOFTWARE_NAME);
    release << "@" << Fosi_MAJOR_VERSION << "." << Fosi_MINOR_VERSION << "." << GIT_NUMBER;
    return release;
}

/// Starts Sentry. Without crash reports the crash backend (crashpad) is not installed at all: only events sent
/// explicitly (the startup ping) can leave the computer.
bool _init(bool with_crash_backend) {
    wxFileName database(wxStandardPaths::Get().GetUserDataDir(), wxEmptyString);
    database.AppendDir(".sentry-native");
    if (!database.DirExists() && !database.Mkdir(wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) {
        wxLogWarning(_("Unable to create the folder '%s', crash reports are disabled."), database.GetPath());
        return false;
    }

    sentry_options_t* options = sentry_options_new();
    sentry_options_set_dsn(options, SENTRY_DSN);
#ifdef __WXMSW__
    sentry_options_set_database_pathw(options, database.GetPath().wc_str());
#else
    sentry_options_set_database_path(options, database.GetPath().utf8_str());
#endif
    sentry_options_set_release(options, _release_name().utf8_str());
#ifdef NDEBUG
    sentry_options_set_environment(options, "production");
#else
    sentry_options_set_environment(options, "development");
    sentry_options_set_debug(options, 1);
#endif
    // Uploads (crashpad included) only happen while consent is given: it lets ApplySettings() stop crash reports
    // immediately, crashpad can't be uninstalled by sentry_close() on macOS.
    sentry_options_set_require_user_consent(options, 1);
    if (!with_crash_backend) {
        sentry_options_set_backend(options, nullptr);
    }
    if (sentry_init(options) != 0) {  // sentry_init takes ownership of options
        wxLogWarning(_("Unable to initialise the crash reporting."));
        return false;
    }
    s_running = true;
    s_crash_backend = with_crash_backend;
    return true;
}

void _set_user(bool send_usage) {
    if (!send_usage) {
        sentry_remove_user();
        return;
    }
    sentry_value_t user = sentry_value_new_object();
    sentry_value_set_by_key(user, "id", sentry_value_new_string(GetInstallationId().utf8_str()));
    sentry_set_user(user);
}

/// One event per application start, grouped in a single Sentry issue: its "users" count is the number of
/// installations (one random id each) and its event count the number of starts.
void _send_startup_ping() {
    sentry_value_t event = sentry_value_new_message_event(SENTRY_LEVEL_INFO, "telemetry", "Application started");
    sentry_value_t fingerprint = sentry_value_new_list();
    sentry_value_append(fingerprint, sentry_value_new_string("fosi-startup-ping"));
    sentry_value_set_by_key(event, "fingerprint", fingerprint);
    sentry_capture_event(event);
}

}  // namespace

wxString GetInstallationId() {
    wxConfigBase* config = wxConfigBase::Get(false);
    wxASSERT(config);
    const wxString key = CONFIG_SECTION + "/" + CONFIG_INSTALL_ID;
    wxString id = config->Read(key, wxEmptyString);
    if (id.IsEmpty()) {
        sentry_uuid_t uuid = sentry_uuid_new_v4();
        char buffer[37];
        sentry_uuid_as_string(&uuid, buffer);
        id = wxString::FromUTF8(buffer);
        config->Write(key, id);
        config->Flush();
    }
    return id;
}

void Start() {
    const Settings settings = _read_settings();
    if (!settings.send_usage && !settings.send_crash) {
        return;
    }
    if (!_init(settings.send_crash)) {
        return;
    }
    _set_user(settings.send_usage);
    sentry_user_consent_give();
    if (settings.send_usage) {
        _send_startup_ping();
    }
}

void ApplySettings() {
    const Settings settings = _read_settings();
    if (!s_running) {
        // Sentry was off: start it for crash reports only, the startup ping was already skipped for this session.
        if (settings.send_crash && _init(true)) {
            _set_user(settings.send_usage);
            sentry_user_consent_give();
        }
        return;
    }
    _set_user(settings.send_usage);
    if (settings.send_crash && !s_crash_backend) {
        // started for the ping only: restart with the crash backend
        sentry_close();
        s_running = false;
        if (_init(true)) {
            _set_user(settings.send_usage);
            sentry_user_consent_give();
        }
        return;
    }
    if (settings.send_crash) {
        sentry_user_consent_give();
    } else {
        // nothing is uploaded anymore, crash reports of this session included
        sentry_user_consent_revoke();
    }
}

void Stop() {
    if (s_running) {
        sentry_close();
        s_running = false;
    }
}

}  // namespace Telemetry
