/***************************************************************************
 preferencedlg.h
 -------------------
 copyright            : (C) 2013 Lucien Schreiber
 email                : lucien.schreiber at gmail dot com
 ***************************************************************************/

#ifndef _PREFERENCEDLG_H_
#define _PREFERENCEDLG_H_

// wxWidgets include
#include "wx/wxprec.h"
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include <wx/clrpicker.h>
#include <wx/propdlg.h>

class PreferenceDlg : public wxPropertySheetDialog {
  public:
    PreferenceDlg(wxWindow* parent);
    virtual ~PreferenceDlg();

  private:
    // "General" page
    wxChoice* m_UnitChoiceCtrl;
    wxColourPickerCtrl* m_BackgroundColourCtrl;
    wxColourPickerCtrl* m_SelectionColourCtrl;
    wxCheckBox* m_RelativePathCtrl;
    wxCheckBox* m_BuildOverviewCtrl;
    // "Updates" page
    wxCheckBox* m_CheckAtStartup;
    wxTextCtrl* m_ProxyInfo;
    // "Telemetry" page
    wxCheckBox* m_ctrl_check_status;
    wxCheckBox* m_ctrl_check_send_crash;

    void _create_controls();
    wxPanel* _create_general_page(wxWindow* parent);
    wxPanel* _create_updates_page(wxWindow* parent);
    wxPanel* _create_telemetry_page(wxWindow* parent);
    void _load_settings();
    bool _save_settings();

    void OnSave(wxCommandEvent& event);

    DECLARE_EVENT_TABLE();
};
#endif
