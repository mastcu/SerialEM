/*
 *  analyzeRonchi.cpp : has function for analyzing ronchigram from laser phase plates
 *
 *  Author: David Mastronarde   email: mast@colorado.edu
 *
 *  Copyright (C) 2026 by the Regents of the University of 
 *  Colorado.  See dist/COPYRIGHT for full copyright notice.
 *
 */

#ifdef _SERIALEM
#include "StdAfx.h"
#include "SerialEM.h"
#endif
#include "b3dutil.h"
#include "analyzeRonchi.h"

#define PI 3.1415926f
#define PIover2 (PI / 2.f)

static float reducedAngle(float angle);

static PrintFunc sPrintFunc = NULL;
static int sDebug = 0;

// A general print function
static void printd(const char *fmt, ...)
{
  va_list args;
  if (!sDebug)
    return;
#ifdef _SERIALEM

  // Unfortunately the printfunc mechanism didn't work from SerialEM
  CString str;
  va_start(args, fmt);
  VarArgToCString(str, (char *)fmt, args);
  va_end(args);
  SEMAppendToLog(str);
#else
  if (!sPrintFunc)
    return;
  va_start(args, fmt);
  sPrintFunc(fmt, args);
  va_end(args);
#endif
}

// Set the print function
void setRonchiPrintFunc(PrintFunc func)
{
  sPrintFunc = func;
}

/* Do the analysis.  This method will find the phases that would shift to the center 
   of the image the peak in the ronchigram that is closest to the center.  It may be
   off by ~pi from the phases directly measured from the FFT.
   Inputs:
   array   contains the image, with no padding or extra pixels
   dtype   data mode, must be SLICE_MODE_FLOAT, BYTE, SHORT, or USHORT
   nx, ny are the dimensions in X and Y
   pixelSize is the pixel size in microns
   reduction1 is the amount to reduce the image for taking the FFT
   padSize is the size of a square array in which to pad the image
   filtType is the antialiasing filter type, 0-5
   reduction2 is the added reduction of the reduced image for finding real-space peaks;
   with a value of 0 it will reduce to a target size of 60 in the smaller dimension
   kernelSigma is the sigma for kernel filtering of that second reduced image
   red1Array can be NULL or can be an array big enough for the first reduced image
   debug can be 1 for printed output, or 2 for saved images
   twoDfft must be todfftc
   Outputs:
   xfreqs, yfreqs:  Frequencies of FFT peaks in X and Y in 1/micron, horizontal
   direction first
   phases:  phases corresponding to the first and second frequencies
   Return value: -1 for error allocating memory, -2 for reductions out of range, -3
   for kernelSigma out of range, -4 for reduced images too small (< 100 for first,
   < 50 for second), -5 for a peak with X value < -0.5, -6 or -7 if 1 or no peaks found
   within range, -8 for unsupported data type, or error returns from selectZoomFilter or
   xoomFiltInterp.
*/
int analyzeLaserRonchigram(void *array, int dtype, int nx, int ny, float pixelSize,
                           int reduction1, int padSize, int filtType, int reduction2,
                           float kernelSigma, float *red1Array, int debug, 
                           float xfreqs[2], float yfreqs[2], float phases[2], 
                           void(*twoDfft)(float *, int, int, int))
{
  float taperFrac = 0.03f;
  float *padArray = NULL, *amplArray = NULL, *red2Array = NULL;
  float *smoothArray = NULL, *inArray = (float *)array;
  int nxRed1, nyRed1, nxRed2, nyRed2, nxTaper, nyTaper, padXdim, amplXdim;
  int ix, iy, irl, ixp[2], iyp[2], indXnear, indYnear, ind, ipk, jnd, numTaken, minInd;
  int kernDim, pol1, pol2, outwidth1, outwidth2, err = 0;
  int allocdRed1 = red1Array == NULL;
  const int maxPeaks = 40, kernLimit = 9;
  float xpeaks[maxPeaks], ypeaks[maxPeaks], peaks[maxPeaks], mat[kernLimit * kernLimit];
  float periodX[2], periodY[2], fx, fy, temp, best1, best2, period;
  float shiftX, shiftY, cenXpeak, cenYpeak;
  float rawPhase[2][2], redPhase[2][2], nearestRaw, nearestRed, try1, try2, dist, minDist;

  sDebug = debug;
  if (reduction1 < 2 || (reduction2 && reduction2 < 2) ||
    B3DMAX(nx, ny) / reduction1 >= padSize || padSize % 2)
    return -2;
  if (kernelSigma < 0.5 || kernelSigma > 10)
    return -3;

  // Get sizes, keep them even so that centering stays the same
  nxRed1 = 2 * (nx / (2 * reduction1));
  nyRed1 = 2 * (ny / (2 * reduction1));
  if (!reduction2) {
    reduction2 = B3DMAX(2, B3DNINT(B3DMIN(nxRed1, nyRed1) / 64.));
  }
  nxRed2 = 2 * (nxRed1 / (2 * reduction2));
  nyRed2 = 2 * (nyRed1 / (2 * reduction2));
  if (nxRed1 < 100 || nyRed1 < 100 || nxRed2 < 50 || nyRed2 < 50)
    return -4;

  nxTaper = B3DNINT(nxRed1 * taperFrac);
  nyTaper = B3DNINT(nyRed1 * taperFrac);

  // X dimension padded for FFT, but amplitude array needs padding for findPeaks
  padXdim = padSize + 2;
  amplXdim = padSize / 2 + 2;
  padArray = B3DMALLOC(float, padXdim * padSize);
  amplArray = B3DMALLOC(float, amplXdim * padSize);
  if (allocdRed1)
    red1Array = B3DMALLOC(float, nxRed1 * nyRed1);
  red2Array = B3DMALLOC(float, nxRed2 * nyRed2);
  smoothArray = B3DMALLOC(float, nxRed2 * nyRed2);
  if (!padArray || !amplArray || (allocdRed1 && !red1Array) || !red2Array || 
    !smoothArray)
    err = -1;
  if (dtype != SLICE_MODE_FLOAT) {
    inArray = B3DMALLOC(float, nx * ny);
    if (!inArray) {
      err = -1;
    } else {
      switch (dtype) {
      case SLICE_MODE_BYTE:
        for (ind = 0; ind < nx * ny; ind++)
          inArray[ind] = (float)(((unsigned char *)array)[ind]);
        break;
      case SLICE_MODE_SHORT:
        for (ind = 0; ind < nx * ny; ind++)
          inArray[ind] = (float)(((short *)array)[ind]);
        break;
      case SLICE_MODE_USHORT:
        for (ind = 0; ind < nx * ny; ind++)
          inArray[ind] = (float)(((unsigned short *)array)[ind]);
        break;
      default:
        err = -8;
      }
    }
  }

  // Get the two reduced images
  B3DCLAMP(filtType, 0, 5);
  if (!err) 
    err = selectZoomFilter(filtType, 1. / reduction1, &outwidth1);
  if (!err)
    err = zoomFiltInterp(inArray, red1Array, nx, ny, nxRed1, nyRed1, (float)nx / 2.f, 
                        (float)ny / 2.f, 0., 0., 0.);
  if (!err)
    err = selectZoomFilter(filtType, 1. / reduction2, &outwidth2);
  if (!err)
    err = zoomFiltInterp(red1Array, red2Array, nxRed1, nyRed1, nxRed2, nyRed2,
                        (float)nxRed1 / 2.f, (float)nyRed1 / 2.f, 0., 0., 0.);
  if (!err) {
    if (debug > 1) {
      mrcWriteImageToFile("reduced1.mrc", red1Array, MRC_MODE_FLOAT, nxRed1, nyRed1);
      mrcWriteImageToFile("reduced2.mrc", red2Array, MRC_MODE_FLOAT, nxRed2, nyRed2);
    }

    // Taper in place
    sliceTaperInPad(red1Array, SLICE_MODE_FLOAT, nxRed1, 0, nxRed1 - 1, 0, nyRed1 - 1,
                    padArray, padXdim, padSize, padSize, nxTaper, nyTaper);
    XCorrMeanZero(padArray, padXdim, padSize, padSize);
    
    if (debug > 1)
      mrcWriteImageToFile("padded.mrc", padArray, 2, padXdim, padSize);
      
    // FFT and shift center of image to origin
    twoDfft(padArray, padSize, padSize, 0);
    fourierShiftImage(padArray, padSize, padSize, -(float)padSize / 2.f,
                      -(float)padSize / 2.f,  amplArray);
    if (debug > 1)
      mrcWriteFFT("FFT.mrc", padArray, padSize, padSize, 1);

    // Take amplitudes
    for (iy = 0; iy < padSize; iy++) {
      for (ix = 0; ix < padSize / 2; ix++) {
        irl = 2 * ix + iy * padXdim;
        amplArray[iy * amplXdim + ix] =
          sqrtf(padArray[irl] * padArray[irl] + padArray[irl + 1] * padArray[irl + 1]);
      }
      amplArray[iy * amplXdim + amplXdim - 2] = 0.;
      amplArray[iy * amplXdim + amplXdim - 1] = 0.;
    }

    // Mirror column at 1 to col at amplXdim - 3 so findPeaks can wrap around properly
    for (iy = 0; iy < padSize; iy++) {
      amplArray[iy * amplXdim + amplXdim - 3] =
        amplArray[(iy ? (padSize - iy) : 0) * amplXdim + 1];
    }

    // Find some peaks, keep it from finding one in the wraparound column
    setPeakFindLimits(0, padSize / 6, -padSize / 6, padSize / 6 , 0);
    XCorrPeakFind(amplArray, amplXdim, padSize, xpeaks, ypeaks, peaks, 4);
    if (debug > 1)
      mrcWriteImageToFile("amplitude.mrc", amplArray, 2, amplXdim, padSize);
  
    // find two not at origin
    numTaken = 0;
    for (ind = 0; ind < 2; ind++) {
      xfreqs[ind] = yfreqs[ind] = phases[ind] = 0.;
    }
    for (ipk = 0; ipk < 4; ipk++) {
      if ((fabs(xpeaks[ipk]) > 2 || fabs(ypeaks[ipk]) > 2) && peaks[ipk] > -1.e20) {
        xfreqs[numTaken] = xpeaks[ipk] / (padSize * pixelSize * reduction1);
        yfreqs[numTaken] = ypeaks[ipk] / (padSize * pixelSize * reduction1);
        dist = sqrtf(xpeaks[ipk] * xpeaks[ipk] + ypeaks[ipk] * ypeaks[ipk]);
        period = (float)padSize / dist;
        periodX[numTaken] = period * xpeaks[ipk] / dist;
        periodY[numTaken] = period * ypeaks[ipk] / dist;
        if (debug)
          printd("Peak %.1f %.1f  period %.1f %.1f\n", xpeaks[ipk], ypeaks[ipk],
                 periodX[numTaken], periodY[numTaken]);
        if (xpeaks[ipk] < -0.5) {
          err = -5;
          break;
        }

        // Get ix below and above and nearest ix; the one below is the only one that
        // can wrap around
        ixp[0] = (int)floor(xpeaks[ipk]);
        fx = xpeaks[ipk] - ixp[0];
        ixp[1] = ixp[0] + 1;
        if (ixp[0] < 0)
          ixp[0] = padSize / 2 - 1;
        indXnear = (fx <= 0.5) ? 0 : 1;

        // Get iy below and above and nearest iy; make one below be in range and keep one
        // above in range
        iyp[0] = (int)floor(ypeaks[ipk]);
        fy = ypeaks[ipk] - iyp[0];
        if (iyp[0] < 0)
          iyp[0] += padSize;
        iyp[1] = (iyp[0] + 1) % padSize;
        indYnear = (fy <= 0.5) ? 0 : 1;

        // Get the raw phase at each point and value reduced to -90 to 90.
        for (jnd = 0; jnd < 2; jnd++) {
          for (ind = 0; ind < 2; ind++) {
            ix = ixp[ind];
            iy = iyp[jnd];
            irl = 2 * ix + iy * padXdim;
            temp = atan2f(padArray[irl + 1], padArray[irl]);
            rawPhase[ind][jnd] = temp;
            redPhase[ind][jnd] = reducedAngle(rawPhase[ind][jnd]);
          }
        }
      
        // And at nearest point
        nearestRaw = rawPhase[indXnear][indYnear];
        nearestRed = reducedAngle(nearestRaw);
      
        // Adjust reduced phases to be consistent for interpolating
        for (jnd = 0; jnd < 2; jnd++) {
          for (ind = 0; ind < 2; ind++) {
          
            // Rotate these reduced vectors if needed to be close to the nearest peak one
            if (fabs(redPhase[ind][jnd] + PI - nearestRed) <
                fabs(redPhase[ind][jnd] - nearestRed))
              redPhase[ind][jnd] += PI;
            if (fabs(redPhase[ind][jnd] - PI - nearestRed) <
                fabs(redPhase[ind][jnd] - nearestRed))
              redPhase[ind][jnd] -= PI;
            if (debug)
              printd("%d %d phase raw %.3f  reduced %.3f\n", ixp[ind], iyp[jnd],
                     rawPhase[ind][jnd], redPhase[ind][jnd]);
          }
        }
        if (debug)
          printd("peak at %d %d phase raw %.3f  reduced %.3f\n", ixp[indXnear],
                 iyp[indYnear], nearestRaw, nearestRed);
      
        // interpolate
        phases[numTaken] = (1.f - fy) * ((1.f -fx) * redPhase[0][0] + fx * redPhase[1][0])
          + fy * ((1.f - fx) * redPhase[0][1] + fx * redPhase[1][1]);
        if (debug)
          printd("Interpolated phase %.3f\n", phases[numTaken]);
      
        numTaken++;
        if (numTaken >= 2)
          break;
      }
    }
    if (numTaken < 2)
      err = numTaken ? -6 : -7;
  }

  if (!err) {

    // Smooth and find peaks
    scaledGaussianKernel(mat, &kernDim, kernLimit, kernelSigma);
    applyKernelFilter(red2Array, smoothArray, nxRed2, nxRed2, nyRed2, mat, kernDim);
    XCorrPeakFind(smoothArray, nxRed2, nyRed2, xpeaks, ypeaks, peaks, maxPeaks);
    if (debug > 1)
      mrcWriteImageToFile("smoothed.mrc", smoothArray, 2, nxRed2, nyRed2);
  
    // It thought the X size was nxRed2 - 2 and adjusted anything above halfway from
    // origin to be negative, so undo that and find peak closest to center
    minDist = 1.e20f;
    for (ind = 0; ind < maxPeaks; ind++) {
      if (peaks[ind] > -1.e20) {
        if (xpeaks[ind] < 0)
          xpeaks[ind] += nxRed2 - 2;
        if (ypeaks[ind] < 0)
          ypeaks[ind] += nyRed2;
        dist = (float)(pow(xpeaks[ind] - nxRed2 / 2., 2.) + pow(ypeaks[ind] - nyRed2 / 2.,
               2.));
        if (dist < minDist) {
          minDist = dist;
          minInd = ind;
        }
      }
    }
    if (debug)
      printd("minInd %d  %.1f %.1f\n", minInd, xpeaks[minInd], ypeaks[minInd]);
  
    // Express as distance from center in the reduced 1 image:
    cenXpeak = (float)(reduction2 * (xpeaks[minInd] - nxRed2 / 2.));
    cenYpeak = (float)(reduction2 * (ypeaks[minInd] - nyRed2 / 2.));
    if (debug)
      printd("Peak nearest to center %.1f %.1f\n", cenXpeak, cenYpeak);
  
    // Check each of 9 possible shifts implied by the different polarities of each phase
    minDist = 1.e20f;
    for (pol1 = -1; pol1 < 2; pol1++) {
      for (pol2 = -1; pol2 < 2; pol2++) {
        try1 = phases[0] + pol1 * PI;
        try2 = phases[1] + pol2 * PI;
        shiftX = periodX[0] * try1 / (2.f * PI) + periodX[1] * try2 / (2.f * PI);
        shiftY = periodY[0] * try1 / (2.f * PI) + periodY[1] * try2 / (2.f * PI);
        dist = sqrtf(powf(cenXpeak + shiftX, 2.f) + powf(cenYpeak + shiftY, 2.f));
        if (debug)
          printd("For phases %.3f %.3f, shift %.1f %.1f  center dist %.1f\n", try1, try2,
                 shiftX, shiftY, dist);
        if (dist < minDist) {
          minDist = dist;
          best1 = try1;
          best2 = try2;
        }
      }
    }

    phases[0] = best1;
    phases[1] = best2;
    if (xfreqs[1] > xfreqs[0]) {
      B3DSWAP(xfreqs[0], xfreqs[1], temp);
      B3DSWAP(yfreqs[0], yfreqs[1], temp);
      B3DSWAP(phases[0], phases[1], temp);
    }
  }
  
  free(padArray);
  free(amplArray);
  if (allocdRed1)
    free(red1Array);
  free(red2Array);
  free(smoothArray);
  if (inArray != array)
    free(inArray);
  return err;
}

static float reducedAngle(float angle)
{
  while (angle < -PIover2)
    angle += PI;
  while (angle >= PIover2)
    angle -= PI;
  return angle;
}
