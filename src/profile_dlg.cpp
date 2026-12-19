/***************************************************************************
 profile_dlg
 -------------------
 copyright            : (C) 2013 Lucien Schreiber
 email                : lucien.schreiber at gmail dot com
 ***************************************************************************/

#include "profile_dlg.h"
#include "vroomgis.h"
#include "vrlayervector.h"
#include "vrlayerraster.h"
#include "profileoperation.h"




Profile_DLG::Profile_DLG( wxWindow* parent, vrViewerLayerManager * viewermanager, wxWindowID id, const wxString& title, const wxPoint& pos, const wxSize& size, long style ) : wxDialog( parent, id, title, pos, size, style ){
    _CreateControls();
    
    ProfileOperation myOperation (viewermanager, NULL);
    wxArrayString myDisplayNames;
    myOperation.GetListRasters(m_AllRaster, myDisplayNames);
    
    if (myDisplayNames.GetCount() != 0) {
        m_RasterList->InsertItems(myDisplayNames, 0);
    }
    m_BtnOkCtrl->Connect( wxEVT_UPDATE_UI, wxUpdateUIEventHandler( Profile_DLG::OnUpdateUITBtnOk ), NULL, this );
    
    SetMinSize(GetSize());
}



Profile_DLG::~Profile_DLG(){
    m_BtnOkCtrl->Disconnect( wxEVT_UPDATE_UI, wxUpdateUIEventHandler( Profile_DLG::OnUpdateUITBtnOk ), NULL, this );
}



void Profile_DLG::OnUpdateUITBtnOk( wxUpdateUIEvent& event ){
    wxArrayInt myCheckedItems;
    m_RasterList->GetCheckedItems(myCheckedItems);
    if (myCheckedItems.GetCount() == 0) {
        event.Enable(false);
        return;
    }
    
    event.Enable( m_TextFilePickerCtrl->GetFileName().IsOk());
}


bool Profile_DLG::TransferDataFromWindow(){
    m_OutFile = m_TextFilePickerCtrl->GetFileName();
    // the export format comes from the extension: XLSX unless CSV is asked
    if (!m_OutFile.GetExt().IsSameAs("csv", false) && !m_OutFile.GetExt().IsSameAs("xlsx", false)) {
        m_OutFile.SetFullName(m_OutFile.GetFullName() + ".xlsx");
    }
    m_SelectedRasterNames.Clear();
    
    wxArrayInt mySelectedIndex;
    m_RasterList->GetCheckedItems(mySelectedIndex);
    for (unsigned int i = 0; i< mySelectedIndex.GetCount(); i++) {
        int myIndex = mySelectedIndex.Item(i);
        m_SelectedRasterNames.Add( m_AllRaster.Item(myIndex) );
    }
    return true;
}



void Profile_DLG::_CreateControls(){
	this->SetSizeHints( wxDefaultSize, wxDefaultSize );
	
	wxBoxSizer* bSizer8;
	bSizer8 = new wxBoxSizer( wxVERTICAL );
	
	wxStaticBoxSizer* sbSizer1;
	sbSizer1 = new wxStaticBoxSizer( new wxStaticBox( this, wxID_ANY, _("Source") ), wxVERTICAL );
	
	wxArrayString m_RasterListChoices;
	m_RasterList = new wxCheckListBox( this, wxID_ANY, wxDefaultPosition, wxSize( 300,150 ), m_RasterListChoices, 0 );
	sbSizer1->Add( m_RasterList, 1, wxALL|wxEXPAND, 5 );
	
	
	bSizer8->Add( sbSizer1, 1, wxEXPAND|wxALL, 5 );
	
	wxStaticBoxSizer* sbSizer13;
	sbSizer13 = new wxStaticBoxSizer( new wxStaticBox( this, wxID_ANY, _("Output") ), wxVERTICAL );
	
	m_TextFilePickerCtrl = new wxFilePickerCtrl( this, wxID_ANY, wxEmptyString, _("Select a file"), _("Excel files (*.xlsx)|*.xlsx|CSV files (*.csv)|*.csv"), wxDefaultPosition, wxSize( -1,-1 ), wxFLP_OVERWRITE_PROMPT|wxFLP_SAVE|wxFLP_USE_TEXTCTRL );
	sbSizer13->Add( m_TextFilePickerCtrl, 1, wxALL|wxEXPAND, 5 );
	
	bSizer8->Add( sbSizer13, 0, wxEXPAND|wxALL, 5 );
	
	wxStdDialogButtonSizer* m_sdbSizer1;
	wxButton* m_sdbSizer1Cancel;
	m_sdbSizer1 = new wxStdDialogButtonSizer();
	m_BtnOkCtrl = new wxButton( this, wxID_OK );
	m_sdbSizer1->AddButton( m_BtnOkCtrl );
	m_sdbSizer1Cancel = new wxButton( this, wxID_CANCEL );
	m_sdbSizer1->AddButton( m_sdbSizer1Cancel );
	m_sdbSizer1->Realize();
	
	bSizer8->Add( m_sdbSizer1, 0, wxALL|wxEXPAND, 5 );
	
	this->SetSizer( bSizer8 );
	this->Layout();
	bSizer8->Fit( this );
	
	this->Centre( wxBOTH );
}
