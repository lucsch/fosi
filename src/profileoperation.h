/***************************************************************************
 profileoperation.h
 -------------------
 copyright            : (C) 2013 Lucien Schreiber
 email                : lucien.schreiber at gmail dot com
 ***************************************************************************/

#ifndef _PROFILEOPERATION_H_
#define _PROFILEOPERATION_H_

#include "wx/wxprec.h"
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif
#include <wx/filename.h>

#include <vector>

class OGRGeometry;
class vrLayerManager;
class vrLayerRasterGDAL;
class vrViewerLayerManager;
class vrViewerTOC;

/// Profiles of a line on rasters, exported to an Excel file
class ProfileOperation {
  public:
    ProfileOperation(vrViewerLayerManager* viewermanager, vrLayerManager* layermanager);
    ~ProfileOperation();

    bool GetListRasters(wxArrayString& fullnames, wxArrayString& displayname);
    OGRGeometry* GetSelectedProfileGeometry(vrViewerTOC* toc);

    /// Export the profiles of the displayed rasters named rasternames (full paths)
    bool DoExportText(OGRGeometry* profile, const wxArrayString& rasternames, const wxFileName& destination);

    /// Export the profile of a 2 vertex line on each raster into an Excel file. Four columns per raster:
    /// row 0 holds the raster file name, row 1 "DISTANCE | X | Y | Z", then one row per point. A raster whose
    /// profile fails is logged and its columns stay empty.
    static bool ExportProfiles(OGRGeometry* profile, const std::vector<vrLayerRasterGDAL*>& rasters,
                               const wxFileName& destination);

  private:
    vrViewerLayerManager* m_ViewerManager;
    vrLayerManager* m_LayerManager;
};

#endif
