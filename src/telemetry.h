/***************************************************************************
 telemetry.h
 -------------------
 copyright            : (C) 2026 Lucien Schreiber
 email                : lucien.schreiber at gmail dot com
 ***************************************************************************/

#ifndef _TELEMETRY_H_
#define _TELEMETRY_H_

#include "wx/wxprec.h"
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

/// Sentry based telemetry: crash reports and an anonymous "startup" ping used to count the users.
/// The user's choices are stored in the wxConfig section TELEMETRY (see PreferenceDlg). The wxConfig
/// object must be created before calling any of these functions.
namespace Telemetry {

/// Initialise Sentry according to the preferences and send the startup ping. Call once in App::OnInit().
void Start();

/// Apply the preferences after they were changed in the preference dialog (starts or stops Sentry).
void ApplySettings();

/// Flush and close Sentry. Call once in App::OnExit().
void Stop();

/// Random identifier of this installation (UUID v4), created and stored in the configuration on first use.
wxString GetInstallationId();

/// Configuration keys (section TELEMETRY)
extern const wxString CONFIG_SECTION;
extern const wxString CONFIG_SEND_USAGE;
extern const wxString CONFIG_SEND_CRASH;
extern const wxString CONFIG_INSTALL_ID;

}  // namespace Telemetry

#endif
