/***************************************************************************
 preferencedlg.cpp
 -------------------
 copyright            : (C) 2013 Lucien Schreiber
 email                : lucien.schreiber at gmail dot com
 ***************************************************************************/

#include "preference_dlg.h"

#include <wx/bookctrl.h>
#include <wx/config.h>
#include <wx/statline.h>

#include "telemetry.h"


BEGIN_EVENT_TABLE(PreferenceDlg, wxPropertySheetDialog)
EVT_BUTTON(wxID_OK, PreferenceDlg::OnSave)
END_EVENT_TABLE()

PreferenceDlg::PreferenceDlg(wxWindow* parent) : wxPropertySheetDialog(parent, wxID_ANY, _("Preferences")) {
    _create_controls();
    _load_settings();
}

PreferenceDlg::~PreferenceDlg() {}

void PreferenceDlg::OnSave(wxCommandEvent& event) {
    _save_settings();
    event.Skip();
}

void PreferenceDlg::_create_controls() {
    wxBookCtrlBase* notebook = GetBookCtrl();
    wxASSERT(notebook);
    notebook->AddPage(_create_general_page(notebook), _("General"), true);
    notebook->AddPage(_create_updates_page(notebook), _("Updates"));
    notebook->AddPage(_create_telemetry_page(notebook), _("Telemetry"));

    CreateButtons();
    LayoutDialog();
}

wxPanel* PreferenceDlg::_create_general_page(wxWindow* parent) {
    wxPanel* panel = new wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL);

    wxFlexGridSizer* grid = new wxFlexGridSizer(5, 2, 0, 0);
    grid->AddGrowableCol(1);
    grid->SetFlexibleDirection(wxBOTH);
    grid->SetNonFlexibleGrowMode(wxFLEX_GROWMODE_SPECIFIED);

    grid->Add(new wxStaticText(panel, wxID_ANY, _("Units:")), 0, wxALL | wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL, 5);
    wxString unitChoices[] = {_("Meters"), _("Degree Minute Second")};
    m_UnitChoiceCtrl = new wxChoice(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, WXSIZEOF(unitChoices),
                                    unitChoices);
    grid->Add(m_UnitChoiceCtrl, 0, wxALL | wxEXPAND, 5);

    grid->Add(new wxStaticText(panel, wxID_ANY, _("Background color:")), 0,
              wxALL | wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL, 5);
    m_BackgroundColourCtrl = new wxColourPickerCtrl(panel, wxID_ANY, *wxBLACK);
    grid->Add(m_BackgroundColourCtrl, 0, wxALL, 5);

    grid->Add(new wxStaticText(panel, wxID_ANY, _("Selection color:")), 0,
              wxALL | wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL, 5);
    m_SelectionColourCtrl = new wxColourPickerCtrl(panel, wxID_ANY, *wxRED);
    grid->Add(m_SelectionColourCtrl, 0, wxALL, 5);

    grid->AddSpacer(0);
    m_RelativePathCtrl = new wxCheckBox(panel, wxID_ANY, _("Save relative path"));
    grid->Add(m_RelativePathCtrl, 0, wxALL, 5);

    grid->AddSpacer(0);
    m_BuildOverviewCtrl = new wxCheckBox(panel, wxID_ANY, _("Build overviews"));
    grid->Add(m_BuildOverviewCtrl, 0, wxALL, 5);

    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(grid, 0, wxEXPAND, 5);
    panel->SetSizer(sizer);
    return panel;
}

wxPanel* PreferenceDlg::_create_updates_page(wxWindow* parent) {
    wxPanel* panel = new wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL);
    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);

    m_CheckAtStartup = new wxCheckBox(panel, wxID_ANY, _("Check for updates at startup"));
    sizer->Add(m_CheckAtStartup, 0, wxALL, 5);

    sizer->Add(new wxStaticText(panel, wxID_ANY, _("Proxy informations:")), 0, wxALL, 5);
    m_ProxyInfo = new wxTextCtrl(panel, wxID_ANY, wxEmptyString);
    sizer->Add(m_ProxyInfo, 0, wxALL | wxEXPAND, 5);
    sizer->Add(new wxStaticText(panel, wxID_ANY, _("Please use the following form: myproxy.com:8080")), 0, wxALL, 5);

    panel->SetSizer(sizer);
    return panel;
}

wxPanel* PreferenceDlg::_create_telemetry_page(wxWindow* parent) {
    wxPanel* panel = new wxPanel( parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL );
	wxBoxSizer* bSizer4;
	bSizer4 = new wxBoxSizer( wxVERTICAL );

	m_ctrl_check_status = new wxCheckBox( panel, wxID_ANY, _("Send anonymous usage statistics"), wxDefaultPosition, wxDefaultSize, 0 );
	m_ctrl_check_status->SetValue(true);
	bSizer4->Add( m_ctrl_check_status, 0, wxALL|wxEXPAND, 5 );

	m_ctrl_check_send_crash = new wxCheckBox( panel, wxID_ANY, _("Send crash reports anonymously "), wxDefaultPosition, wxDefaultSize, 0 );
	m_ctrl_check_send_crash->SetValue(true);
	bSizer4->Add( m_ctrl_check_send_crash, 0, wxALL, 5 );

	auto m_staticline2 = new wxStaticLine( panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLI_HORIZONTAL );
	bSizer4->Add( m_staticline2, 0, wxEXPAND | wxALL, 5 );

	auto *m_textCtrl2 = new wxTextCtrl( panel, wxID_ANY, _("Telemetry is completely anonymous, used strictly to improve the app, and never shared with third parties."), wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE|wxTE_READONLY );
	bSizer4->Add( m_textCtrl2, 1, wxALL|wxEXPAND, 5 );

	panel->SetSizer( bSizer4 );
    return panel;
}

void PreferenceDlg::_load_settings() {
    wxConfigBase* config = wxConfigBase::Get(false);
    wxASSERT(config);

    config->SetPath("GENERAL");
    m_UnitChoiceCtrl->SetSelection(config->ReadLong("PREF_UNIT_TYPE", 0));
    m_BackgroundColourCtrl->SetColour(config->ReadObject("PREF_BACKGROUND_COLOUR", *wxWHITE));
    m_SelectionColourCtrl->SetColour(config->ReadObject("SELECTION_COLOUR", *wxRED));
    m_RelativePathCtrl->SetValue(config->ReadBool("SAVE_RELATIVE_PATH", true));
    m_BuildOverviewCtrl->SetValue(config->ReadBool("BUILD_OVERVIEW", true));
    config->SetPath("..");

    config->SetPath("INTERNET");
    m_CheckAtStartup->SetValue(config->ReadBool("CHECK_AT_STARTUP", true));
    m_ProxyInfo->SetValue(config->Read("PROXY_INFO", wxEmptyString));
    config->SetPath("..");

    config->SetPath(Telemetry::CONFIG_SECTION);
    m_ctrl_check_status->SetValue(config->ReadBool(Telemetry::CONFIG_SEND_USAGE, true));
    m_ctrl_check_send_crash->SetValue(config->ReadBool(Telemetry::CONFIG_SEND_CRASH, true));
    config->SetPath("..");
}

bool PreferenceDlg::_save_settings() {
    wxConfigBase* config = wxConfigBase::Get(false);
    if (config == nullptr) {
        return false;
    }

    config->SetPath("GENERAL");
    config->Write("PREF_BACKGROUND_COLOUR", m_BackgroundColourCtrl->GetColour());
    config->Write("SELECTION_COLOUR", m_SelectionColourCtrl->GetColour());
    config->Write("PREF_UNIT_TYPE", m_UnitChoiceCtrl->GetSelection());
    config->Write("SAVE_RELATIVE_PATH", m_RelativePathCtrl->GetValue());
    config->Write("BUILD_OVERVIEW", m_BuildOverviewCtrl->GetValue());
    config->SetPath("..");

    config->SetPath("INTERNET");
    config->Write("CHECK_AT_STARTUP", m_CheckAtStartup->GetValue());
    config->Write("PROXY_INFO", m_ProxyInfo->GetValue());
    config->SetPath("..");

    config->SetPath(Telemetry::CONFIG_SECTION);
    config->Write(Telemetry::CONFIG_SEND_USAGE, m_ctrl_check_status->GetValue());
    config->Write(Telemetry::CONFIG_SEND_CRASH, m_ctrl_check_send_crash->GetValue());
    config->SetPath("..");
    config->Flush();
    return true;
}
