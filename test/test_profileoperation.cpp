#include <cpl_conv.h>
#include <cpl_string.h>
#include <gdal_priv.h>
#include <gtest/gtest.h>
#include <ogr_geometry.h>
#include <ogrsf_frmts.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/utils.h>

#include <memory>
#include <string>
#include <vector>

#include "profileoperation.h"
#include "vrlayerraster.h"

namespace {

// One sheet of an XLSX file: its name, the header and the numbers of each row
struct Sheet {
    std::string name;
    std::vector<std::string> columns;
    std::vector<std::vector<double>> rows;
};

std::vector<Sheet> ReadXlsx(const wxString& path) {
    const char* drivers[] = {"XLSX", nullptr};
    const char* options[] = {"HEADERS=FORCE", nullptr};
    std::unique_ptr<GDALDataset> ds(GDALDataset::Open(path.utf8_str(), GDAL_OF_VECTOR, drivers, options));
    std::vector<Sheet> sheets;
    if (!ds) {
        ADD_FAILURE() << "unable to open " << path;
        return sheets;
    }
    for (OGRLayer* layer : ds->GetLayers()) {
        Sheet sheet;
        sheet.name = layer->GetName();
        OGRFeatureDefn* defn = layer->GetLayerDefn();
        for (int i = 0; i < defn->GetFieldCount(); i++) {
            sheet.columns.push_back(defn->GetFieldDefn(i)->GetNameRef());
        }
        for (auto& feature : layer) {
            std::vector<double> row;
            for (int i = 0; i < defn->GetFieldCount(); i++) {
                row.push_back(feature->GetFieldAsDouble(i));
            }
            sheet.rows.push_back(row);
        }
        sheets.push_back(sheet);
    }
    return sheets;
}

std::string ReadAll(const wxString& path) {
    wxFFile file(path, "rb");
    std::string content;
    EXPECT_TRUE(file.IsOpened());
    char buffer[4096];
    size_t read;
    while ((read = file.Read(buffer, sizeof(buffer))) > 0) {
        content.append(buffer, read);
    }
    return content;
}

// Lines of a CSV file (CRLF), split on ";" (no quoted field contains a separator here)
std::vector<std::vector<std::string>> CsvRows(const std::string& content) {
    std::vector<std::vector<std::string>> rows;
    size_t pos = 0;
    while (pos < content.size()) {
        size_t end = content.find("\r\n", pos);
        EXPECT_NE(end, std::string::npos) << "line without CRLF";
        if (end == std::string::npos) {
            end = content.size();
        }
        std::vector<std::string> row;
        const std::string line = content.substr(pos, end - pos);
        size_t start = 0, sep;
        while ((sep = line.find(';', start)) != std::string::npos) {
            row.push_back(line.substr(start, sep - start));
            start = sep + 1;
        }
        row.push_back(line.substr(start));
        rows.push_back(row);
        pos = end + 2;
    }
    return rows;
}

// GeoTIFF of 10 x 5 pixels of 1 m, upper left corner at (0, 5), z = 10 * column (0 m in the first column:
// a valid altitude, the raster has no NoData value).
void CreateDem(const wxFileName& path) {
    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GTiff");
    ASSERT_NE(driver, nullptr);
    GDALDataset* ds = driver->Create(path.GetFullPath().utf8_str(), 10, 5, 1, GDT_Float32, nullptr);
    ASSERT_NE(ds, nullptr);
    double geotransform[6] = {0.0, 1.0, 0.0, 5.0, 0.0, -1.0};
    ds->SetGeoTransform(geotransform);
    std::vector<float> values(10 * 5);
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 10; col++) {
            values[row * 10 + col] = 10.f * col;
        }
    }
    ASSERT_EQ(ds->GetRasterBand(1)->RasterIO(GF_Write, 0, 0, 10, 5, values.data(), 10, 5, GDT_Float32, 0, 0), CE_None);
    GDALClose(ds);
}

// A new empty folder for the files of one test. Not wxFileName::CreateTempFileName: on Windows it keeps only 3
// letters of the prefix and a number taken from the clock, so the test processes that ctest runs in parallel got
// the same file names. The process id makes the folder unique between processes, the counter within one.
wxFileName CreateTestDir() {
    for (int i = 0;; i++) {
        wxFileName dir = wxFileName::DirName(wxFileName::GetTempDir());
        dir.AppendDir(wxString::Format("fosi-test-%lu-%d", wxGetProcessId(), i));
        if (!dir.DirExists()) {
            EXPECT_TRUE(dir.Mkdir());
            return dir;
        }
    }
}

class ProfileExport : public ::testing::Test {
  protected:
    wxFileName m_dir;
    wxFileName m_dem;
    wxFileName m_xlsx;
    wxFileName m_csv;
    std::unique_ptr<vrLayerRasterGDAL> m_layer_ptr = std::make_unique<vrLayerRasterGDAL>();
    vrLayerRasterGDAL& m_layer = *m_layer_ptr;

    void SetUp() override {
        m_dir = CreateTestDir();
        m_dem = wxFileName(m_dir.GetPath(), "fosi-dem.tif");
        m_xlsx = wxFileName(m_dir.GetPath(), "fosi-profile.xlsx");
        m_csv = wxFileName(m_dir.GetPath(), "fosi-profile.csv");
        CreateDem(m_dem);
        ASSERT_TRUE(m_layer.Open(m_dem));
    }
    void TearDown() override {
        m_layer_ptr.reset();  // Windows can't delete an open file
        wxFileName::Rmdir(m_dir.GetPath(), wxPATH_RMDIR_RECURSIVE);
    }

    std::string DemName() const {
        return std::string(m_dem.GetFullName().utf8_str());
    }
};

const std::vector<std::string> kColumns = {"DISTANCE", "X", "Y", "Z"};

}  // namespace

TEST_F(ProfileExport, XlsxWritesDistanceXYZ) {
    OGRLineString line;
    line.addPoint(0.5, 2.5);
    line.addPoint(8.5, 2.5);
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer}, m_xlsx));

    std::vector<Sheet> sheets = ReadXlsx(m_xlsx.GetFullPath());
    ASSERT_EQ(sheets.size(), 1u);
    EXPECT_EQ(sheets[0].name, DemName());
    EXPECT_EQ(sheets[0].columns, kColumns);

    // 8 m with pixels of 1 m: 9 points, one per pixel centre
    ASSERT_EQ(sheets[0].rows.size(), 9u);
    for (int i = 0; i < 9; i++) {
        EXPECT_DOUBLE_EQ(sheets[0].rows[i][0], i) << "point " << i;
        EXPECT_DOUBLE_EQ(sheets[0].rows[i][1], 0.5 + i) << "point " << i;
        EXPECT_DOUBLE_EQ(sheets[0].rows[i][2], 2.5) << "point " << i;
        EXPECT_DOUBLE_EQ(sheets[0].rows[i][3], 10.0 * i) << "point " << i;
    }
}

TEST_F(ProfileExport, XlsxOneSheetPerRaster) {
    // a missing raster has no sheet, the same raster twice gets two distinct sheet names
    OGRLineString line;
    line.addPoint(1.5, 0.5);
    line.addPoint(1.5, 4.5);
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {nullptr, &m_layer, &m_layer}, m_xlsx));

    std::vector<Sheet> sheets = ReadXlsx(m_xlsx.GetFullPath());
    ASSERT_EQ(sheets.size(), 2u);
    EXPECT_EQ(sheets[0].name, DemName());
    EXPECT_EQ(sheets[1].name, DemName() + " (2)");
    for (const Sheet& sheet : sheets) {
        // vertical line in column 1: constant z = 10, y going up
        ASSERT_EQ(sheet.rows.size(), 5u);
        for (int i = 0; i < 5; i++) {
            EXPECT_DOUBLE_EQ(sheet.rows[i][0], i);
            EXPECT_DOUBLE_EQ(sheet.rows[i][2], 0.5 + i);
            EXPECT_DOUBLE_EQ(sheet.rows[i][3], 10.0);
        }
    }
}

TEST_F(ProfileExport, XlsxSheetNamesAreValidForExcel) {
    // at most 31 characters, without []:*?/\ and unique without regard to case
    wxFileName dem(m_dem.GetPath(), "[fosi] a raster with a very long file name.tif");
    CreateDem(dem);
    {
        vrLayerRasterGDAL layer;  // closed at the end of the block
        ASSERT_TRUE(layer.Open(dem));
        OGRLineString line;
        line.addPoint(0.5, 2.5);
        line.addPoint(8.5, 2.5);
        EXPECT_TRUE(ProfileOperation::ExportProfiles(&line, {&layer, &layer}, m_xlsx));
    }
    wxRemoveFile(dem.GetFullPath());

    std::vector<Sheet> sheets = ReadXlsx(m_xlsx.GetFullPath());
    ASSERT_EQ(sheets.size(), 2u);
    EXPECT_EQ(sheets[0].name, "_fosi_ a raster with a very lon");
    EXPECT_EQ(sheets[1].name, "_fosi_ a raster with a very (2)");
}

// The pixel containing the point is read, even in its right half (vroomGIS rounded the pixel coordinates
// before 774c3bd and read the next pixel).
TEST_F(ProfileExport, ReadsThePixelUnderThePoint) {
    OGRLineString line;
    line.addPoint(0.75, 2.5);
    line.addPoint(8.75, 2.5);
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer}, m_xlsx));

    std::vector<Sheet> sheets = ReadXlsx(m_xlsx.GetFullPath());
    ASSERT_EQ(sheets.size(), 1u);
    ASSERT_EQ(sheets[0].rows.size(), 9u);
    for (int i = 0; i < 9; i++) {
        EXPECT_DOUBLE_EQ(sheets[0].rows[i][3], 10.0 * i) << "point " << i;
    }
}

TEST_F(ProfileExport, XlsxLineWithMoreThanTwoVerticesGivesAnEmptySheet) {
    // vroomGIS only profiles 2 vertex lines (bug 6): the file is valid, the sheet is empty (GDAL writes no
    // header without rows)
    OGRLineString line;
    line.addPoint(0.5, 2.5);
    line.addPoint(4.5, 2.5);
    line.addPoint(8.5, 0.5);
    wxLogNull no_log;
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer}, m_xlsx));

    std::vector<Sheet> sheets = ReadXlsx(m_xlsx.GetFullPath());
    ASSERT_EQ(sheets.size(), 1u);
    EXPECT_EQ(sheets[0].name, DemName());
    EXPECT_TRUE(sheets[0].rows.empty());
}

TEST_F(ProfileExport, XlsxWithoutRasterHasOneSheet) {
    OGRLineString line;
    line.addPoint(0.5, 2.5);
    line.addPoint(8.5, 2.5);
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {nullptr}, m_xlsx));

    std::vector<Sheet> sheets = ReadXlsx(m_xlsx.GetFullPath());
    ASSERT_EQ(sheets.size(), 1u);
    EXPECT_TRUE(sheets[0].rows.empty());
}

TEST_F(ProfileExport, XlsxOverwritesAnExistingFile) {
    OGRLineString line;
    line.addPoint(1.5, 0.5);
    line.addPoint(1.5, 4.5);
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer, &m_layer}, m_xlsx));
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer}, m_xlsx));

    std::vector<Sheet> sheets = ReadXlsx(m_xlsx.GetFullPath());
    ASSERT_EQ(sheets.size(), 1u);
    EXPECT_EQ(sheets[0].rows.size(), 5u);
}

TEST_F(ProfileExport, CsvWritesOneRowPerPoint) {
    OGRLineString line;
    line.addPoint(0.5, 2.5);
    line.addPoint(8.5, 2.5);
    // a missing raster is skipped, each other raster adds its rows
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer, nullptr, &m_layer}, m_csv));

    const std::string content = ReadAll(m_csv.GetFullPath());
    ASSERT_EQ(content.substr(0, 3), "\xEF\xBB\xBF");  // UTF-8 BOM, for Excel
    std::vector<std::vector<std::string>> rows = CsvRows(content.substr(3));
    ASSERT_EQ(rows.size(), 1u + 2u * 9u);
    EXPECT_EQ(rows[0], (std::vector<std::string>{"RASTER", "DISTANCE", "X", "Y", "Z"}));
    for (int r = 0; r < 2; r++) {
        for (int i = 0; i < 9; i++) {
            const std::vector<std::string>& row = rows[1 + r * 9 + i];
            ASSERT_EQ(row.size(), 5u);
            EXPECT_EQ(row[0], DemName());
            EXPECT_DOUBLE_EQ(CPLAtof(row[1].c_str()), i) << "point " << i;
            EXPECT_DOUBLE_EQ(CPLAtof(row[2].c_str()), 0.5 + i) << "point " << i;
            EXPECT_EQ(row[3], "2.5");  // a dot as decimal separator, whatever the locale
            EXPECT_DOUBLE_EQ(CPLAtof(row[4].c_str()), 10.0 * i) << "point " << i;
        }
    }
}

TEST_F(ProfileExport, CsvQuotesARasterNameWithASeparator) {
    wxFileName dem(m_dem.GetPath(), "fosi;dem.tif");
    CreateDem(dem);
    {
        vrLayerRasterGDAL layer;  // closed at the end of the block
        ASSERT_TRUE(layer.Open(dem));
        OGRLineString line;
        line.addPoint(1.5, 0.5);
        line.addPoint(1.5, 4.5);
        EXPECT_TRUE(ProfileOperation::ExportProfiles(&line, {&layer}, m_csv));
    }
    wxRemoveFile(dem.GetFullPath());

    const std::string content = ReadAll(m_csv.GetFullPath());
    EXPECT_NE(content.find("\r\n\"fosi;dem.tif\";0;1.5;0.5;10\r\n"), std::string::npos) << content;
}

TEST_F(ProfileExport, CsvLineWithMoreThanTwoVerticesGivesOnlyTheHeader) {
    OGRLineString line;
    line.addPoint(0.5, 2.5);
    line.addPoint(4.5, 2.5);
    line.addPoint(8.5, 0.5);
    wxLogNull no_log;
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer}, m_csv));
    EXPECT_EQ(ReadAll(m_csv.GetFullPath()), "\xEF\xBB\xBFRASTER;DISTANCE;X;Y;Z\r\n");
}

TEST_F(ProfileExport, NeedsALine) {
    OGRPoint point(1, 1);
    wxLogNull no_log;
    for (const wxFileName& destination : {m_xlsx, m_csv}) {
        EXPECT_FALSE(ProfileOperation::ExportProfiles(&point, {&m_layer}, destination));
        EXPECT_FALSE(ProfileOperation::ExportProfiles(nullptr, {&m_layer}, destination));
        EXPECT_FALSE(destination.FileExists());
    }
}

TEST_F(ProfileExport, UnwritableDestinationFails) {
    OGRLineString line;
    line.addPoint(0.5, 2.5);
    line.addPoint(8.5, 2.5);
    wxLogNull no_log;
    CPLPushErrorHandler(CPLQuietErrorHandler);
    for (const char* name : {"out.xlsx", "out.csv"}) {
        wxFileName destination("/this/folder/does/not/exist", name);
        EXPECT_FALSE(ProfileOperation::ExportProfiles(&line, {&m_layer}, destination)) << name;
    }
    CPLPopErrorHandler();
}
