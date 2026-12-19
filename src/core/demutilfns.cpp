#include "demutil.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include "tmpercent.h"
#include <ogrsf_frmts.h>

//#include <boost/format.hpp>

void rasterizeMask( const char* shapeFName, const char* myMaskFName, int pixW, int pixH, double myGeoTransf[], GDALDriver *myDriver, int fg, int bg) {
    GDALDataset *shapeDataSource = (GDALDataset*) GDALOpenEx(shapeFName, GDAL_OF_VECTOR, NULL, NULL, NULL);
    OGRLayerH myShapeLayerOGR = shapeDataSource->GetLayer( 0 );
	GDALDataset* myDataSetMask = myDriver->Create( myMaskFName, pixW, pixH, 1, GDT_Byte, NULL );
	myDataSetMask->SetGeoTransform( myGeoTransf );
	myDataSetMask->GetRasterBand(1)->Fill(bg);
	int bl[] = {1};
	double bv = fg;
	CPLErr res = GDALRasterizeLayers( myDataSetMask, 1, bl, 1, &myShapeLayerOGR, NULL, NULL, &bv, NULL, NULL, NULL );
    GDALClose( shapeDataSource );
	GDALClose( myDataSetMask );
}



void saveResDiffs( int nX, int nY, DynArray<MEMARRAYTYPE> &dvResZ, const DynArray<MEMARRAYTYPE> &dvOriZ
	             , const DynArray<unsigned char> &dvFixed, GDALRasterBand *resDiffs
				 , int offsetX, int offsetY, GDALRasterBand *resDO ) {

	//double nodata = -1.7976931348623e+308;
	//double nodata = std::numeric_limits<double>::min();
	double nodata = std::numeric_limits<float>::lowest();

	if( resDiffs || resDO ) {
		for( int row = 0; row < nY; row++ )
			for( int col = 0; col < nX; col++ )
				if( dvFixed[row][col] || fabs(dvResZ[row][col] - dvOriZ[row][col]) < dTolerance )
					dvResZ[row][col] = nodata;
				else
					dvResZ[row][col] = dvOriZ[row][col] - dvResZ[row][col];

		if( resDiffs ) {
			resDiffs->SetNoDataValue(nodata);
			CPLErr err = resDiffs->RasterIO( GF_Write, 0, 0, nX, nY, dvResZ[0], nX, nY, GDT_TYPE, 0, 0 );
            if (err != CE_None){
                wxLogError("Error setting no data value");
            }
		}

		if( resDO ) {
			resDO->SetNoDataValue(nodata);
			CPLErr err = resDO->RasterIO( GF_Write, offsetX, offsetY, nX, nY, dvResZ[0], nX, nY, GDT_TYPE, 0, 0 );
            if (err != CE_None){
                wxLogError("Error setting no data value");
            }
		}
	}
}



double mmin4( double a, double b, double c, double d, bool (*comp)(MEMARRAYTYPE, MEMARRAYTYPE) ) {
	double minv = a;
	minv = comp(minv, b) ? b : minv;
	minv = comp(minv, c) ? c : minv;
	minv = comp(minv, d) ? d : minv;
	return minv;
}



double returnSlope( const DynArray<MEMARRAYTYPE> &dvZ, double dx, double dy, int row, int col ) {
	double x[2], y[2], z[2];
	double px, py, pz, norm;

	x[0] = dx * 2;
	y[0] = 0;
	z[0] = dvZ[row][col+1] - dvZ[row][col-1];

	x[1] = 0;
	y[1] = dy * 2;
	z[1] = dvZ[row+1][col] - dvZ[row-1][col];

	px = -z[0] * y[1];
	py = -x[0] * z[1];
	pz = fabs(x[0] * y[1]);

	norm = sqrt( px*px + py*py );
	return atan2(norm, pz);
}



bool fitPlaneV( const DynArray<MEMARRAYTYPE> &dvZ, int nX, int nY, double dx, double dy
	         , int row, int col, double pixR
			 , double &a, double &b, double &c ) {
	int numPoints = 0;
	int ipixR = ceil(pixR);
	double (*points)[3] = new double[(ipixR*2+1)*(ipixR*2+1)][3];
	for(int r1 = -ipixR; r1 <= ipixR; r1++ )
		for(int c1 = -ipixR; c1 <= ipixR; c1++ ) {
			int r2 = row + r1, c2 = col + c1;
			if( (r1 || c1) && r2 >= 0 && r2 < nY && c2 >= 0 && c2 < nX && sqrt(double(r1*r1+c1*c1)) <= pixR + dTolerance ) {
				points[numPoints][0] = dx*c1;
				points[numPoints][1] = dy*r1;
				points[numPoints][2] = dvZ[r2][c2];
				numPoints++;
			}
		}
	bool result = numPoints > 0 && HeightPlaneFit3( numPoints, points, a, b, c );
	delete[] points;
	return result;
}



bool compLT( MEMARRAYTYPE a, MEMARRAYTYPE b ) {
	return a < b;
}



bool compGT( MEMARRAYTYPE a, MEMARRAYTYPE b ) {
	return a > b;
}



namespace {

/// True if v is the NoData value of the DEM (NaN included)
inline bool isNoData( MEMARRAYTYPE v, bool hasNoData, MEMARRAYTYPE noData ) {
	if( !hasNoData )
		return false;
	if( std::isnan(noData) )
		return std::isnan(v);
	return v == noData;
}

/// Pixels that keep their original value: borders, user mask (fixed != 0), NoData pixels and pixels within
/// radius pixels of a NoData pixel (they would otherwise use the NoData value as a neighbour).
void buildFixedMask( DynArray<unsigned char> &dvSkip, const DynArray<MEMARRAYTYPE> &dvOriZ, GDALRasterBand *fixed
	               , int nX, int nY, bool hasNoData, MEMARRAYTYPE noData, int radius ) {
	if( fixed ) {
		CPLErr err = fixed->RasterIO( GF_Read, 0, 0, nX, nY, dvSkip[0], nX, nY, GDT_Byte, 0, 0 );
		if( err != CE_None ) {
			wxLogError("Error in demFit: reading the mask");
		}
	} else {
		memset( dvSkip[0], 0, sizeof(unsigned char) * nX * nY );
	}
	if( !hasNoData )
		return;
	for( int row = 0; row < nY; row++ )
		for( int col = 0; col < nX; col++ ) {
			if( !isNoData( dvOriZ[row][col], hasNoData, noData ) )
				continue;
			for( int r = std::max(0, row - radius); r <= std::min(nY - 1, row + radius); r++ )
				for( int c = std::max(0, col - radius); c <= std::min(nX - 1, col + radius); c++ )
					dvSkip[r][c] = 1;
		}
}

}  // namespace



int demFit( enumMethod method, GDALRasterBand *resZ, GDALRasterBand *oriZ, GDALRasterBand *fixed, double dx, double dy
	      , ParFit &param, GDALRasterBand *baseZ, GDALRasterBand *resDiffs, int offsetX, int offsetY
		  , GDALRasterBand *resZO, GDALRasterBand *resDO ) {
	int nX = (fixed ? fixed : oriZ)->GetXSize(), nY = (fixed ? fixed : oriZ)->GetYSize();

	bool (*comp)(MEMARRAYTYPE, MEMARRAYTYPE) = (param.increasing ? compLT : compGT);
	int grsign = (param.increasing ? 1 : -1);

	DynArray<MEMARRAYTYPE> dvOriZ(nY, nX);
	CPLErr err = oriZ->RasterIO( GF_Read, offsetX, offsetY, nX, nY, dvOriZ[0], nX, nY, GDT_TYPE, 0, 0 );
    if(err != CE_None){
        wxLogError("Error in demFit");
    }

	int hasNoDataFlag = FALSE;
	const double noDataValue = oriZ->GetNoDataValue( &hasNoDataFlag );
	const bool hasNoData = hasNoDataFlag != FALSE;
	const MEMARRAYTYPE noData = static_cast<MEMARRAYTYPE>( noDataValue );

	// pixels never modified, NoData included
	DynArray<unsigned char> dvFixed( nY, nX );
	buildFixedMask( dvFixed, dvOriZ, fixed, nX, nY, hasNoData, noData
	              , method == planefit ? static_cast<int>(ceil(param.pixR)) : 1 );

	DynArray<MEMARRAYTYPE> dvBaseZ( param.deepening == ParFit::lowerLimit ? nY : 0, param.deepening == ParFit::lowerLimit ? nX : 0 );
	if( param.deepening == ParFit::lowerLimit ) {
        CPLErr err3 = baseZ->RasterIO(GF_Read, offsetX, offsetY, nX, nY, dvBaseZ[0], nX, nY, GDT_TYPE, 0, 0);
        if(err3 != CE_None){
            wxLogError("Error in demFit");
        }
    }

	// Two buffers exchanged after each iteration: dvResZ holds the surface of the previous iteration, dvBorder
	// receives the new one. Every non fixed pixel is written at each iteration, the fixed ones keep their
	// original value in both buffers. Each pixel only depends on dvResZ: the rows can be computed in parallel
	// and the result doesn't depend on the number of threads.
	DynArray<MEMARRAYTYPE> dvResZ(nY, nX);
	dvResZ.copy( dvOriZ );
	DynArray<MEMARRAYTYPE> dvBorder( nY, nX );
	dvBorder.copy( dvResZ );
	int k = 1, c = 0;

	// local copies: the compiler keeps them in registers inside the OpenMP loop
	const double maxThickness = param.maxThickness;
	const double tolerance = param.tolerance;
	const double mindiff = param.mindiff;
	const bool bSlopeLimit = param.bSlopeLimit;
	const double dSlopeLimit = param.dSlopeLimit;
	const double pixR = param.pixR;
	const int deepening = param.deepening;
	// same as comp, inlined (comparison in MEMARRAYTYPE as comp does)
	const bool increasing = param.increasing;
	auto better = [increasing]( MEMARRAYTYPE a, MEMARRAYTYPE b ) { return increasing ? a < b : a > b; };
    
    tmPercent myPercent (param.maxiter);
	while( k > 0 && c < param.maxiter ) {
		k = 0;
		c++;
#ifdef _OPENMP
#pragma omp parallel for reduction(+:k) schedule(dynamic, 8)
#endif
		for( int row = 1; row < nY - 1; row++ ) {
			// rows used by the 4 neighbours scheme
			const MEMARRAYTYPE *zUp = dvResZ[row-1], *z = dvResZ[row], *zDown = dvResZ[row+1];
			const MEMARRAYTYPE *zOri = dvOriZ[row];
			const MEMARRAYTYPE *zBase = deepening == ParFit::lowerLimit ? dvBaseZ[row] : NULL;
			const unsigned char *zFixed = dvFixed[row];
			MEMARRAYTYPE *zNew = dvBorder[row];
			for( int col = 1; col < nX - 1; col++ ) {
				if( zFixed[col] )
					continue;
				switch(method) {
				case SLBL: {
					double min4 = z[col];
					double lowval = 0.0;  // unused in normal mode
					switch( deepening ) {
					case ParFit::normal:
						break;
					case ParFit::notDeepening:
						lowval = mmin4( zUp[col], zDown[col], z[col-1], z[col+1], comp );
						break;
					case ParFit::lowerLimit:
						lowval = zBase[col];
						break;
					}
					int isMod = 0;
					if( fabs(zOri[col] - z[col]) - dTolerance > maxThickness ) {
						min4 = zOri[col] + grsign * maxThickness;
					} else {
						double diff_z_y = fabs(zUp[col] - zDown[col]);
						double diff_z_x = fabs(z[col-1] - z[col+1]);
						double slope = 0;
						if( bSlopeLimit )
							slope = returnSlope(dvResZ, dx, dy, row, col);
						double mean = tolerance;
						if( diff_z_y > diff_z_x )
							mean += (zUp[col] + zDown[col]) / 2;
						else
							mean += (z[col-1] + z[col+1]) / 2;
						if( better(z[col], mean) ) {
							if( fabs(zOri[col] - mean) - dTolerance <= maxThickness )
								min4 = mean;
							else
								min4 = zOri[col] + grsign * maxThickness;
							if( bSlopeLimit && slope < dSlopeLimit ) {
								min4 = mean - tolerance;
								lowval = min4;
							}
							isMod = 1;
							if( deepening != ParFit::normal && better( lowval, min4 ) )
								min4 = lowval;
						}
					}
					zNew[col] = min4;
					if( fabs(z[col] - zNew[col]) > mindiff )
						k += isMod;
				} break;
				case planefit: {
					double a, b, cp;
					if( fitPlaneV( dvResZ, nX, nY, dx, dy, row, col, pixR, a, b, cp ) && comp(dvResZ[row][col], cp)
						&& fabs(dvOriZ[row][col] - cp) < maxThickness
						&& (!bSlopeLimit || atan(sqrt(a*a+b*b))>dSlopeLimit))
						zNew[col] = cp;
					else
						zNew[col] = dvResZ[row][col];

					if( dvResZ[row][col] - zNew[col] > mindiff )
						k++;
				} break;
				case LIP: {
					double avg = (zUp[col] + z[col-1] + zDown[col] + z[col+1]) / 4;

					if( deepening != ParFit::notDeepening || better(z[col], avg) )
						zNew[col] = avg;
					else
						zNew[col] = z[col];

					if( fabs(z[col] - zNew[col]) > mindiff )
						k++;
				} break;
				}
			}
		}
		dvResZ.swap( dvBorder );
		
        // update optional wxProgressDialog
        if (param.reportProgressDlg != NULL){
            if (param.reportProgressDlg->WasCancelled() == true) {
                return DEMFIT_CANCELLED;
            }
            
            myPercent.SetValue(c);
            if (myPercent.IsNewStep() == true) {
                param.reportProgressDlg->Update(myPercent.GetPercent(), wxString::Format(_("Please wait (Iteration: %d)"), c));
            }
        }

        // optional callback, returns false to cancel
        if( param.reportProgress && param.reportInterval > 0 && !(c % param.reportInterval) ) {
            if( !param.reportProgress(wxString::Format("Iteration: %d", c).utf8_str(), param.reportObject) ) {
                return DEMFIT_CANCELLED;
            }
        }
	}

	if( resZ ) {
		if( hasNoData ) {
			resZ->SetNoDataValue( noDataValue );
		}
        CPLErr err4 = resZ->RasterIO(GF_Write, 0, 0, nX, nY, dvResZ[0], nX, nY, GDT_TYPE, 0, 0);
        if(err4 != CE_None){
            wxLogError("Error in demFit: resZ");
        }
    }

	if( resZO ) {
        CPLErr err5 = resZO->RasterIO(GF_Write, offsetX, offsetY, nX, nY, dvResZ[0], nX, nY, GDT_TYPE, 0, 0);
        if(err5 != CE_None){
            wxLogError("Error in demFit: resZ0");
        }
    }

	param.volume = 0;
	for( int row = 0; row < nY; row++ )
		for( int col = 0; col < nX; col++ )
			if( !isNoData( dvOriZ[row][col], hasNoData, noData ) )
				param.volume += dvOriZ[row][col] - dvResZ[row][col];

	param.volume *= fabs(dx) * fabs(dy);

	if( param.increasing )
		param.volume = -param.volume;

	saveResDiffs( nX, nY, dvResZ, dvOriZ, dvFixed, resDiffs, offsetX, offsetY, resDO );
	return c;
}



void hsi2rgb( double H, double S, double I, double &R, double &G, double &B ) {
	if (I==0.0) {
		// black image
		R = G = B = 0;
	} else if (S==0.0) {
		// grayscale image
		R = G = B = I;
	} else if (H<1.0/6.0) { // red domain; green acending
		double domainOffset = H;
		R = I;
		B = I * (1-S);
		G = B + (I-B)*domainOffset*6;
	} else if (H<2.0/6) { // yellow domain; red acending
		double domainOffset = H - 1.0/6.0;
		G = I;
		B = I * (1-S);
		R = G - (I-B)*domainOffset*6;
	} else if (H<3.0/6) { // green domain; blue descending
		double domainOffset = H-2.0/6;
		G = I;
		R = I * (1-S);
		B = R + (I-R)*domainOffset * 6;
	} else if (H<4.0/6) { // cyan domain, green acsending
		double domainOffset = H - 3.0/6;
		B = I;
		R = I * (1-S);
		G = B - (I-R) * domainOffset * 6;
	} else if (H<5.0/6) { // blue domain, red ascending
		double domainOffset = H - 4.0/6;
		B = I;
		G = I * (1-S);
		R = G + (I-G) * domainOffset * 6;
	} else { // magenta domain, blue descending
		double domainOffset = H - 5.0/6;
		R = I;
		G = I * (1-S);
		B = R - (I-G) * domainOffset * 6;
	}
}


double planeSlopes( GDALDataset *res, GDALRasterBand *oriZ, double dx, double dy, double pixR ) {
	int nX = oriZ->GetXSize(), nY = oriZ->GetYSize();

	DynArray<MEMARRAYTYPE> dvOriZ(nY, nX);
	CPLErr err6 = oriZ->RasterIO( GF_Read,  0, 0, nX, nY, dvOriZ[0], nX, nY, GDT_TYPE, 0, 0 );
    if(err6 != CE_None){
        wxLogError("Error in planeSlopes");
    }

	DynArray<unsigned char> dvr(nY, nX);
	DynArray<unsigned char> dvg(nY, nX);
	DynArray<unsigned char> dvb(nY, nX);

	double maxslope = 0;
	double maxorient = -M_PI, minorient = M_PI;

	for( int row = 0; row < nY; row++ )
		for( int col = 0; col < nX; col++ ) {
			double a, b, c;
			if( fitPlaneV( dvOriZ, nX, nY, dx, dy, row, col, pixR, a, b, c ) ) {
				double orient = atan2( a, b );
				double slope = atan( sqrt( a*a + b*b ) );
				double H = orient / (2*M_PI);
				H = H < 0 ? 1 + H : H;
				double S = 2 * slope / M_PI;
				double R, G, B;
				hsi2rgb( H, S, 1, R, G, B );
				dvr[row][col] = R * 255;
				dvg[row][col] = G * 255;
				dvb[row][col] = B * 255;
				maxslope = maxslope > slope ? maxslope : slope;
				maxorient = maxorient > orient ? maxorient : orient;
				minorient = minorient < orient ? minorient : orient;
			} else
				dvr[row][col] = dvg[row][col] = dvb[row][col] = 255;
		}

	CPLErr err_band1 = res->GetRasterBand(1)->RasterIO( GF_Write, 0, 0, nX, nY, dvr[0], nX, nY, GDT_Byte, 0, 0 );
    CPLErr err_band2 = res->GetRasterBand(2)->RasterIO( GF_Write, 0, 0, nX, nY, dvg[0], nX, nY, GDT_Byte, 0, 0 );
    CPLErr err_band3 = res->GetRasterBand(3)->RasterIO( GF_Write, 0, 0, nX, nY, dvb[0], nX, nY, GDT_Byte, 0, 0 );
    if (err_band1 != CE_None || err_band2 != CE_None || err_band3 != CE_None){
        wxLogError("Error writing image bands!");
    }

	printf( "MinOrient: %g\nMaxOrient: %g\n", minorient * 180. / M_PI, maxorient * 180. / M_PI);

	return maxslope * 180. / M_PI;
}


bool hasNoData( GDALRasterBand *inpZ, int nX, int nY, int offsetX, int offsetY ) {
	DynArray<double> dvInpZ(nY, nX);
	CPLErr err = inpZ->RasterIO( GF_Read, offsetX, offsetY, nX, nY, dvInpZ[0], nX, nY, GDT_Float64, 0, 0 );
    if (err != CE_None){
        wxLogError("Error reading raster (hasNoData)");
    }
	int success;
	double nodata = inpZ->GetNoDataValue( &success );
	for( int row = 0; row < nY; row++ )
		for( int col = 0; col < nX; col++ )
			if( dvInpZ[row][col] == nodata || fabs(dvInpZ[row][col]) > 1e4 )
				return true;
	return false;
}
