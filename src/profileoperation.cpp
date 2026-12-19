/***************************************************************************
 profileoperation.cpp
 -------------------
 copyright            : (C) 2013 Lucien Schreiber
 email                : lucien.schreiber at gmail dot com
 ***************************************************************************/

#include "profileoperation.h"

#include <cpl_conv.h>
#include <cpl_string.h>
#include <gdal_priv.h>
#include <ogrsf_frmts.h>
#include <wx/ffile.h>

#include <array>
#include <set>
#include <string>

#include "vrlayerraster.h"
#include "vrlayervector.h"
#include "vroomgis.h"
#include "vroperationvectorprofiler.h"

ProfileOperation::ProfileOperation(vrViewerLayerManager* viewermanager, vrLayerManager* layermanager) {
    m_ViewerManager = viewermanager;
    m_LayerManager = layermanager;
}

ProfileOperation::~ProfileOperation() {}

bool ProfileOperation::GetListRasters(wxArrayString& fullnames, wxArrayString& displayname) {
    wxASSERT(m_ViewerManager);

    fullnames.Clear();
    displayname.Clear();

    for (int i = 0; i < m_ViewerManager->GetCount(); i++) {
        vrLayer* myLayer = m_ViewerManager->GetRenderer(i)->GetLayer();
        wxASSERT(myLayer);

        if (myLayer->GetType() > vrDRIVER_VECTOR_MEMORY && myLayer->GetType() <= vrDRIVER_RASTER_SGRD7) {
            displayname.Add(myLayer->GetDisplayName().GetFullName());
            fullnames.Add(myLayer->GetFileName().GetFullPath());
        }
    }
    return fullnames.GetCount() != 0;
}

OGRGeometry* ProfileOperation::GetSelectedProfileGeometry(vrViewerTOC* toc) {
    wxASSERT(toc);

    int mySelLayer = toc->GetSelection();
    if (mySelLayer == wxNOT_FOUND) {
        wxLogWarning(_("No layer Selected! Select a layer!"));
        return NULL;
    }

    vrRenderer* myRenderer = m_ViewerManager->GetRenderer(mySelLayer);
    if (myRenderer == NULL || myRenderer->GetLayer()->GetType() > vrDRIVER_VECTOR_MEMORY) {
        wxLogWarning(_("Incorrect layer type selected! Select a vector layer"));
        return NULL;
    }

    vrLayerVectorOGR* myLayer = static_cast<vrLayerVectorOGR*>(myRenderer->GetLayer());
    if (myLayer->GetSelectedIDs()->GetCount() != 1) {
        wxLogWarning(_("Select one feature to create profile on it!"));
        return NULL;
    }
    if (wkbFlatten(myLayer->GetGeometryType()) != wkbLineString) {
        wxLogWarning(_("Incorrect geometry: profile is only working with line layers!"));
        return NULL;
    }

    OGRFeature* myFeature = myLayer->GetFeature(myLayer->GetSelectedIDs()->Item(0));
    if (myFeature == NULL) {
        wxLogError(_("Unable to get feature: %ld"), myLayer->GetSelectedIDs()->Item(0));
        return NULL;
    }

    OGRGeometry* myGeom = myFeature->GetGeometryRef()->clone();
    OGRFeature::DestroyFeature(myFeature);
    return myGeom;
}

bool ProfileOperation::DoExportText(OGRGeometry* profile, const wxArrayString& rasternames,
                                    const wxFileName& destination) {
    wxASSERT(m_ViewerManager);
    std::vector<vrLayerRasterGDAL*> rasters;
    for (unsigned int i = 0; i < rasternames.GetCount(); i++) {
        vrRenderer* myRenderer = m_ViewerManager->GetRenderer(rasternames.Item(i));
        if (myRenderer == NULL) {
            wxLogError(_("Error getting raster: %s"), rasternames.Item(i));
            rasters.push_back(NULL);  // keeps the column of the other rasters
            continue;
        }
        rasters.push_back(static_cast<vrLayerRasterGDAL*>(myRenderer->GetLayer()));
    }
    return ExportProfiles(profile, rasters, destination);
}

namespace {

const char* const kColumns[] = {"DISTANCE", "X", "Y", "Z"};

/// Profile of a line on one raster: one (distance, x, y, z) row per point
struct RasterProfile {
    wxString rasterName;
    std::vector<std::array<double, 4>> points;
};

RasterProfile ComputeProfile(OGRGeometry* profile, vrLayerRasterGDAL* raster) {
    RasterProfile result;
    const wxFileName myRasterName = raster->GetFileName();
    result.rasterName = myRasterName.GetFullName();

    vrOperationVectorProfiler myProfiler(profile, raster);
    if (myProfiler.DoProfile() == false) {
        wxLogError(_("Error computing profile on: %s"), myRasterName.GetFullPath());
        return result;
    }

    const double myDist = myProfiler.GetIncrementDistance();
    const double myXStep = myProfiler.GetIncrementX();
    const double myYStep = myProfiler.GetIncrementY();

    OGRPoint myOriginPt;
    static_cast<OGRLineString*>(profile)->getPoint(0, &myOriginPt);
    wxArrayDouble* myResults = myProfiler.GetResultRef();
    wxASSERT(myResults);

    double myD = 0.0;
    double myX = myOriginPt.getX();
    double myY = myOriginPt.getY();
    for (unsigned int d = 0; d < myResults->GetCount(); d++) {
        result.points.push_back({myD, myX, myY, myResults->Item(d)});
        myD += myDist;
        myX += myXStep;
        myY += myYStep;
    }
    return result;
}

/// Excel sheet name: at most 31 characters, none of []:*?/\, not starting or ending with an apostrophe, unique
/// (case insensitive) in the workbook
wxString SheetName(const wxString& rastername, std::set<wxString>& used) {
    wxString base = rastername;
    for (const char* forbidden : {"[", "]", ":", "*", "?", "/", "\\"}) {
        base.Replace(forbidden, "_");
    }
    if (base.StartsWith("'")) {
        base[0] = '_';
    }
    if (base.EndsWith("'")) {
        base.Last() = '_';
    }
    if (base.IsEmpty()) {
        base = "Profile";
    }
    base = base.Left(31);

    wxString name = base;
    for (int n = 2; used.count(name.Lower()) != 0; n++) {
        const wxString suffix = wxString::Format(" (%d)", n);
        name = base.Left(31 - suffix.length()) + suffix;
    }
    used.insert(name.Lower());
    return name;
}

/// One sheet per raster with the columns DISTANCE, X, Y, Z (GDAL XLSX driver)
bool WriteXlsx(std::vector<RasterProfile> profiles, const wxFileName& destination) {
    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("XLSX");
    if (driver == NULL) {
        wxLogError(_("The GDAL XLSX driver is not available!"));
        return false;
    }

    // the XLSX driver refuses to create a file that exists (the user already accepted to overwrite it)
    const wxString myPath = destination.GetFullPath();
    if (destination.FileExists() && wxRemoveFile(myPath) == false) {
        wxLogError(_("Unable to overwrite: '%s'"), myPath);
        return false;
    }

    GDALDataset* myDataset = driver->Create(myPath.utf8_str(), 0, 0, 0, GDT_Unknown, NULL);
    if (myDataset == NULL) {
        wxLogError(_("Unable to create: '%s' (%s)"), myPath, wxString::FromUTF8(CPLGetLastErrorMsg()));
        return false;
    }

    // a workbook needs at least one sheet
    if (profiles.empty()) {
        profiles.push_back(RasterProfile());
    }

    bool myOk = true;
    std::set<wxString> myUsedNames;
    for (const RasterProfile& myProfile : profiles) {
        const wxString mySheetName = SheetName(myProfile.rasterName, myUsedNames);
        OGRLayer* myLayer = myDataset->CreateLayer(mySheetName.utf8_str(), NULL, wkbNone, NULL);
        if (myLayer == NULL) {
            wxLogError(_("Unable to create the sheet '%s'"), mySheetName);
            myOk = false;
            break;
        }
        for (const char* myColumn : kColumns) {
            OGRFieldDefn myField(myColumn, OFTReal);
            if (myLayer->CreateField(&myField) != OGRERR_NONE) {
                myOk = false;
            }
        }
        for (const std::array<double, 4>& myPoint : myProfile.points) {
            OGRFeature myFeature(myLayer->GetLayerDefn());
            for (int c = 0; c < 4; c++) {
                myFeature.SetField(c, myPoint[c]);
            }
            if (myLayer->CreateFeature(&myFeature) != OGRERR_NONE) {
                myOk = false;
            }
        }
    }

    // the file is written when the dataset is closed
    if (GDALClose(myDataset) != CE_None) {
        myOk = false;
    }
    if (myOk == false) {
        wxLogError(_("Error writing: '%s'"), myPath);
    }
    return myOk;
}

/// Shortest decimal text (with a dot) giving back the same double
std::string CsvNumber(double value) {
    char myBuffer[64];
    CPLsnprintf(myBuffer, sizeof(myBuffer), "%.15g", value);
    if (CPLAtof(myBuffer) != value) {
        CPLsnprintf(myBuffer, sizeof(myBuffer), "%.17g", value);
    }
    return myBuffer;
}

/// Quoted (RFC 4180) when holding a separator, a quote or a line break
std::string CsvText(const wxString& text) {
    std::string myText(text.utf8_str());
    if (myText.find_first_of(";\"\r\n") == std::string::npos) {
        return myText;
    }
    std::string myQuoted = "\"";
    for (char c : myText) {
        if (c == '"') {
            myQuoted += '"';
        }
        myQuoted += c;
    }
    return myQuoted + "\"";
}

/// UTF-8 with a BOM, ";" separator (Excel with a French or German locale), one row per point:
/// RASTER;DISTANCE;X;Y;Z
bool WriteCsv(const std::vector<RasterProfile>& profiles, const wxFileName& destination) {
    std::string myContent =
        "\xEF\xBB\xBF"
        "RASTER";
    for (const char* myColumn : kColumns) {
        myContent += std::string(";") + myColumn;
    }
    myContent += "\r\n";

    for (const RasterProfile& myProfile : profiles) {
        const std::string myRaster = CsvText(myProfile.rasterName);
        for (const std::array<double, 4>& myPoint : myProfile.points) {
            myContent += myRaster;
            for (double myValue : myPoint) {
                myContent += ";" + CsvNumber(myValue);
            }
            myContent += "\r\n";
        }
    }

    wxFFile myFile(destination.GetFullPath(), "wb");
    if (myFile.IsOpened() == false) {
        wxLogError(_("Unable to open: '%s'"), destination.GetFullName());
        return false;
    }
    if (myFile.Write(myContent.data(), myContent.size()) != myContent.size() || myFile.Close() == false) {
        wxLogError(_("Error writing: '%s'"), destination.GetFullPath());
        return false;
    }
    return true;
}

}  // namespace

bool ProfileOperation::ExportProfiles(OGRGeometry* profile, const std::vector<vrLayerRasterGDAL*>& rasters,
                                      const wxFileName& destination) {
    if (profile == NULL || wkbFlatten(profile->getGeometryType()) != wkbLineString) {
        wxLogError(_("Profile: a line is needed!"));
        return false;
    }

    std::vector<RasterProfile> myProfiles;
    for (vrLayerRasterGDAL* myRaster : rasters) {
        if (myRaster != NULL) {
            myProfiles.push_back(ComputeProfile(profile, myRaster));
        }
    }

    if (destination.GetExt().IsSameAs("csv", false)) {
        return WriteCsv(myProfiles, destination);
    }
    return WriteXlsx(myProfiles, destination);
}
