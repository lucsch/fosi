#include <gdal_priv.h>
#include <gtest/gtest.h>
#include <ogr_geometry.h>
#include <wx/filename.h>

#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "profileoperation.h"
#include "vrlayerraster.h"

namespace {

// Cells of a BIFF2 file written by Excel: (row, col) -> number or text
struct Sheet {
    std::map<std::pair<int, int>, double> numbers;
    std::map<std::pair<int, int>, std::string> texts;
    bool ended = false;
};

std::string Text(const Sheet& sheet, int row, int col) {
    auto it = sheet.texts.find(std::make_pair(row, col));
    return it == sheet.texts.end() ? std::string() : it->second;
}

double Number(const Sheet& sheet, int row, int col) {
    auto it = sheet.numbers.find(std::make_pair(row, col));
    return it == sheet.numbers.end() ? -1e300 : it->second;
}

int ReadU16(const std::vector<unsigned char>& data, size_t pos) {
    return data[pos] | (data[pos + 1] << 8);
}

Sheet ReadSheet(const wxString& path) {
    std::ifstream in(path.fn_str(), std::ios::binary);
    std::vector<unsigned char> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    Sheet sheet;
    size_t pos = 0;
    while (pos + 4 <= data.size()) {
        const int type = ReadU16(data, pos);
        const int len = ReadU16(data, pos + 2);
        const size_t body = pos + 4;
        if (type == 0x0203) {  // NUMBER: row, col, attributes, double
            double value = 0;
            std::memcpy(&value, &data[body + 6], sizeof(value));
            sheet.numbers[std::make_pair(ReadU16(data, body), ReadU16(data, body + 2))] = value;
        } else if (type == 0x0204) {  // LABEL: row, col, attributes, length, characters
            const int size = ReadU16(data, body + 6);
            sheet.texts[std::make_pair(ReadU16(data, body), ReadU16(data, body + 2))] =
                std::string(reinterpret_cast<const char*>(&data[body + 8]), size);
        } else if (type == 0x000A) {
            sheet.ended = true;
        }
        pos = body + len;
    }
    return sheet;
}

// GeoTIFF of 10 x 5 pixels of 1 m, upper left corner at (0, 5), z = 100 + 10 * column. No 0 m altitude:
// without NoData, vroomGIS takes 0 as the NoData value (the profile gives -9999 there).
class ProfileExport : public ::testing::Test {
  protected:
    wxFileName m_dem;
    wxString m_xls;
    vrLayerRasterGDAL m_layer;

    void SetUp() override {
        m_dem = wxFileName(wxFileName::CreateTempFileName("fosi-dem"));
        wxRemoveFile(m_dem.GetFullPath());
        m_dem.SetExt("tif");
        m_xls = wxFileName::CreateTempFileName("fosi-profile");

        GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GTiff");
        ASSERT_NE(driver, nullptr);
        GDALDataset* ds = driver->Create(m_dem.GetFullPath().utf8_str(), 10, 5, 1, GDT_Float32, nullptr);
        ASSERT_NE(ds, nullptr);
        double geotransform[6] = {0.0, 1.0, 0.0, 5.0, 0.0, -1.0};
        ds->SetGeoTransform(geotransform);
        std::vector<float> values(10 * 5);
        for (int row = 0; row < 5; row++) {
            for (int col = 0; col < 10; col++) {
                values[row * 10 + col] = 100.f + 10.f * col;
            }
        }
        ASSERT_EQ(ds->GetRasterBand(1)->RasterIO(GF_Write, 0, 0, 10, 5, values.data(), 10, 5, GDT_Float32, 0, 0),
                  CE_None);
        GDALClose(ds);
        ASSERT_TRUE(m_layer.Open(m_dem));
    }
    void TearDown() override {
        wxRemoveFile(m_dem.GetFullPath());
        wxRemoveFile(m_xls);
    }
};

}  // namespace

TEST_F(ProfileExport, WritesDistanceXYZ) {
    OGRLineString line;
    // points in the left quarter of the pixels: see DISABLED_ReadsThePixelUnderThePoint
    line.addPoint(0.25, 2.5);
    line.addPoint(8.25, 2.5);
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer}, m_xls));

    Sheet sheet = ReadSheet(m_xls);
    EXPECT_TRUE(sheet.ended);
    EXPECT_EQ(Text(sheet, 0, 0), std::string(m_dem.GetFullName().utf8_str()));
    EXPECT_EQ(Text(sheet, 1, 0), "DISTANCE");
    EXPECT_EQ(Text(sheet, 1, 1), "X");
    EXPECT_EQ(Text(sheet, 1, 2), "Y");
    EXPECT_EQ(Text(sheet, 1, 3), "Z");

    // 8 m with pixels of 1 m: 9 points, one per pixel
    EXPECT_EQ(sheet.numbers.size(), 9u * 4u);
    for (int i = 0; i < 9; i++) {
        EXPECT_DOUBLE_EQ(Number(sheet, 2 + i, 0), i) << "point " << i;
        EXPECT_DOUBLE_EQ(Number(sheet, 2 + i, 1), 0.25 + i) << "point " << i;
        EXPECT_DOUBLE_EQ(Number(sheet, 2 + i, 2), 2.5) << "point " << i;
        EXPECT_DOUBLE_EQ(Number(sheet, 2 + i, 3), 100.0 + 10.0 * i) << "point " << i;
    }
}

TEST_F(ProfileExport, OneGroupOfColumnsPerRaster) {
    // a missing raster keeps its 4 columns empty, the next raster goes to columns 4 to 7
    OGRLineString line;
    line.addPoint(1.25, 0.5);
    line.addPoint(1.25, 4.5);
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {nullptr, &m_layer}, m_xls));

    Sheet sheet = ReadSheet(m_xls);
    EXPECT_EQ(Text(sheet, 0, 0), "");
    EXPECT_EQ(Text(sheet, 1, 4), "DISTANCE");
    // vertical line in column 1: constant z = 110, y going up
    EXPECT_EQ(sheet.numbers.size(), 5u * 4u);
    for (int i = 0; i < 5; i++) {
        EXPECT_DOUBLE_EQ(Number(sheet, 2 + i, 4), i);
        EXPECT_DOUBLE_EQ(Number(sheet, 2 + i, 6), 0.5 + i);
        EXPECT_DOUBLE_EQ(Number(sheet, 2 + i, 7), 110.0);
    }
}

// vroomGIS (vrLayerRasterGDAL::GetPixelValue) rounds the pixel coordinates instead of truncating them: a point
// in the right half of a pixel reads the next pixel (x = 0.75 gives column 1, z = 110). Enable once fixed in
// vroomGIS.
TEST_F(ProfileExport, DISABLED_ReadsThePixelUnderThePoint) {
    OGRLineString line;
    line.addPoint(0.75, 2.5);
    line.addPoint(8.75, 2.5);
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer}, m_xls));

    Sheet sheet = ReadSheet(m_xls);
    for (int i = 0; i < 9; i++) {
        EXPECT_DOUBLE_EQ(Number(sheet, 2 + i, 3), 100.0 + 10.0 * i) << "point " << i;
    }
}

TEST_F(ProfileExport, LineWithMoreThanTwoVerticesGivesAnEmptySheet) {
    // vroomGIS only profiles 2 vertex lines (bug 6): the file is valid but holds no data
    OGRLineString line;
    line.addPoint(0.5, 2.5);
    line.addPoint(4.5, 2.5);
    line.addPoint(8.5, 0.5);
    wxLogNull no_log;
    ASSERT_TRUE(ProfileOperation::ExportProfiles(&line, {&m_layer}, m_xls));

    Sheet sheet = ReadSheet(m_xls);
    EXPECT_TRUE(sheet.ended);
    EXPECT_TRUE(sheet.numbers.empty());
}

TEST_F(ProfileExport, NeedsALine) {
    OGRPoint point(1, 1);
    wxLogNull no_log;
    EXPECT_FALSE(ProfileOperation::ExportProfiles(&point, {&m_layer}, m_xls));
    EXPECT_FALSE(ProfileOperation::ExportProfiles(nullptr, {&m_layer}, m_xls));
}
