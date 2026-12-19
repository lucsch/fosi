#include <gdal_priv.h>
#include <gtest/gtest.h>
#include <wx/init.h>
#include <wx/log.h>

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);

    // wxWidgets base library (wxString, wxLog, wxFileName) and GDAL drivers (MEM)
    wxInitializer wx_init;
    if (!wx_init.IsOk()) {
        return 1;
    }
    wxLog::SetActiveTarget(new wxLogStderr());
    GDALAllRegister();

    return RUN_ALL_TESTS();
}
