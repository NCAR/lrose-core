// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
// ** Copyright UCAR (c) 1990 - 2026                                         
// ** University Corporation for Atmospheric Research (UCAR)                 
// ** National Center for Atmospheric Research (NCAR)                        
// ** Boulder, Colorado, USA                                                 
// ** BSD licence applies - redistribution and use in source and binary      
// ** forms, with or without modification, are permitted provided that       
// ** the following conditions are met:                                      
// ** 1) If the software is modified to produce derivative works,            
// ** such modified software should be clearly marked, so as not             
// ** to confuse it with the version available from UCAR.                    
// ** 2) Redistributions of source code must retain the above copyright      
// ** notice, this list of conditions and the following disclaimer.          
// ** 3) Redistributions in binary form must reproduce the above copyright   
// ** notice, this list of conditions and the following disclaimer in the    
// ** documentation and/or other materials provided with the distribution.   
// ** 4) Neither the name of UCAR nor the names of its contributors,         
// ** if any, may be used to endorse or promote products derived from        
// ** this software without specific prior written permission.               
// ** DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND WITHOUT ANY EXPRESS  
// ** OR IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED      
// ** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.    
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
////////////////////////////////////////////////////////////////
// FileLayout.hh
//
// Private header of the TitanDP serializer: the group, dimension and
// variable names the storms and tracks files share, their storage
// settings, and the file-level attributes and commit scalars.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_FILELAYOUT_HH
#define TITANDP_FILELAYOUT_HH

#include <cstdint>
#include <string>
#include <titan/dp/CommitInfo.hh>

namespace titan_dp {
namespace layout {

// groups (TitanData.pdf)

inline constexpr const char *kScansGrp = "scans";
inline constexpr const char *kStormsGrp = "storms";
inline constexpr const char *kGpropsGrp = "gprops";
inline constexpr const char *kLayersGrp = "layers";
inline constexpr const char *kHistGrp = "hist";
inline constexpr const char *kRunsGrp = "runs";
inline constexpr const char *kProjRunsGrp = "proj_runs";
inline constexpr const char *kDpParamsGrp = "dp_params";   // in storms
inline constexpr const char *kTracksGrp = "tracks";
inline constexpr const char *kSimpleGrp = "simple";
inline constexpr const char *kComplexGrp = "complex";
inline constexpr const char *kEntriesGrp = "entries";

// dimensions

inline constexpr const char *kScansDim = "n_scans";
inline constexpr const char *kStormsDim = "n_storms";
inline constexpr const char *kPolyDim = "n_poly";
inline constexpr const char *kLayersDim = "n_layers";
inline constexpr const char *kHistDim = "n_hist";
inline constexpr const char *kRunsDim = "n_runs";
inline constexpr const char *kProjRunsDim = "n_proj_runs";
inline constexpr const char *kWeightsDim = "max_forecast_weights";
inline constexpr const char *kSimpleDim = "n_simple";
inline constexpr const char *kParentLinksDim = "n_parent_links";
inline constexpr const char *kChildLinksDim = "n_child_links";
inline constexpr const char *kComplexDim = "max_complex";
inline constexpr const char *kEntriesDim = "n_entries";

// root scalars

inline constexpr const char *kNScansCommitted = "n_scans_committed";
inline constexpr const char *kWriteInProgress = "write_in_progress";
inline constexpr const char *kModifyCode = "modify_code";
inline constexpr const char *kNScans = "n_scans";

// Chunk lengths on the row dimensions. Storm-level tables get about a
// day of rows for a single radar per chunk, runs much more, since they
// dominate the file (design doc §4.3).

inline constexpr size_t kChunkScans = 256;
inline constexpr size_t kChunkStorms = 1024;
inline constexpr size_t kChunkLayers = 8192;
inline constexpr size_t kChunkHist = 8192;
inline constexpr size_t kChunkRuns = 65536;
inline constexpr size_t kChunkSimple = 1024;
inline constexpr size_t kChunkLinks = 1024;
inline constexpr size_t kChunkEntries = 4096;

// Global attributes of a new file: Conventions, titan_data_model_version,
// file_type ("storms" or "tracks"), file_state ("live"), day, source.

void putFileAtts(int ncid, const std::string &fileType, int64_t dayTime);

// Define the commit scalars in the root group of a new file, and the
// other root scalars given.

void defCommitScalars(int ncid);

// Read and write the commit scalars. Reading a file without them (the
// TitanData layout) gives n_scans as the committed count.

CommitInfo getCommitScalars(int ncid);
void putCommitScalars(int ncid, const CommitInfo &info);

// wall-clock time, unix seconds

int64_t timeNow();

} // namespace layout
} // namespace titan_dp

#endif
