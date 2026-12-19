/***************************************************************************
 profileoperation.cpp
 -------------------
 copyright            : (C) 2013 Lucien Schreiber
 email                : lucien.schreiber at gmail dot com
 ***************************************************************************/

#include "profileoperation.h"

#include "Excel.h"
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

bool ProfileOperation::ExportProfiles(OGRGeometry* profile, const std::vector<vrLayerRasterGDAL*>& rasters,
                                      const wxFileName& destination) {
    if (profile == NULL || wkbFlatten(profile->getGeometryType()) != wkbLineString) {
        wxLogError(_("Profile: a line is needed!"));
        return false;
    }

    Excel myExcel;
    if (myExcel.Open((const char*)destination.GetFullPath().mb_str(wxConvUTF8)) == false) {
        wxLogError(_("Unable to open: '%s'"), destination.GetFullName());
        return false;
    }

    myExcel.Begin();
    /* file structure is:
    rastername
    distance | X | Y | Z
     0 | 1 | 2 | 3
     ...
    */
    for (unsigned int i = 0; i < rasters.size(); i++) {
        if (rasters[i] == NULL) {
            continue;
        }
        const wxFileName myRasterName = rasters[i]->GetFileName();
        vrOperationVectorProfiler myProfiler(profile, rasters[i]);
        if (myProfiler.DoProfile() == false) {
            wxLogError(_("Error computing profile on: %s"), myRasterName.GetFullPath());
            continue;
        }

        // write xls header
        myExcel.Write(0, i * 4, myRasterName.GetFullName().mb_str(wxConvUTF8));
        myExcel.Write(1, i * 4, "DISTANCE");
        myExcel.Write(1, (i * 4) + 1, "X");
        myExcel.Write(1, (i * 4) + 2, "Y");
        myExcel.Write(1, (i * 4) + 3, "Z");

        // write xls data
        double myDist = myProfiler.GetIncrementDistance();
        double myXStep = myProfiler.GetIncrementX();
        double myYStep = myProfiler.GetIncrementY();

        OGRPoint myOriginPt;
        static_cast<OGRLineString*>(profile)->getPoint(0, &myOriginPt);
        wxArrayDouble* myResults = myProfiler.GetResultRef();
        wxASSERT(myResults);

        double myD = 0.0;
        double myX = myOriginPt.getX();
        double myY = myOriginPt.getY();

        for (unsigned int d = 0; d < myResults->GetCount(); d++) {
            myExcel.Write(2 + d, i * 4, myD);
            myExcel.Write(2 + d, (i * 4) + 1, myX);
            myExcel.Write(2 + d, (i * 4) + 2, myY);
            myExcel.Write(2 + d, (i * 4) + 3, myResults->Item(d));

            myD += myDist;
            myX += myXStep;
            myY += myYStep;
        }
    }

    myExcel.End();
    return true;
}
