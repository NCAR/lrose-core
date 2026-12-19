// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2026
// ** University Corporation for Atmospheric Research (UCAR)
// ** National Center for Atmospheric Research (NCAR)
// ** Boulder, Colorado, USA
// ** BSD license applies - redistribution and use in source and binary
// ** forms, with or without modification, are permitted provided that the
// ** copyright notice, conditions, and disclaimer are retained.
// ** THIS SOFTWARE IS PROVIDED "AS IS" WITHOUT EXPRESS OR IMPLIED WARRANTY.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
///////////////////////////////////////////////////////////////
//
// MdvSim.cc
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Nov 2026
//
///////////////////////////////////////////////////////////////
//
// MdvSim is intended to simulate MDV files in a realtime
// scenario.
//
// MdvSim loops through a set of MDV files, changes their times
// (to wall-clock time, or keeping the input times), and writes them
// to an output dir at the pace of the data.
//
// NetCDF inputs written as NetCDF are copied, and only the times
// are changed in the copy; other inputs are read, retimed and
// written with Mdvx.
//
///////////////////////////////////////////////////////////////

#include "MdvSim.hh"

#include <Mdv/DsMdvx.hh>
#include <Mdv/MdvxField.hh>
#include <Mdv/NcfMdv.hh>
#include <Radx/RadxPath.hh>
#include <didss/RapDataDir.hh>
#include <dsserver/DsLdataInfo.hh>
#include <netcdf.h>
#include <toolsa/DateTime.hh>
#include <toolsa/Path.hh>
#include <toolsa/pmu.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits.h>
#include <set>
#include <sstream>
#include <time.h>
#include <unistd.h>

using namespace std;

//////////////////////////////////////////////////
// constructor

MdvSim::MdvSim(int argc, char **argv) :
        OK(TRUE),
        _progName("MdvSim"),
        _paramsPath((char *) "unknown"),
        _stopRequested(0),
        _procmapRegistered(false),
        _archiveStart(0),
        _archiveEnd(0)
{

  // read command line args
  
  if (_args.parse(argc, argv, _progName)) {
    cerr << "ERROR - " << _progName << ": invalid command line" << endl;
    OK = FALSE;
    return;
  }

  // load parameters
  
  if (_params.loadFromArgs(argc, argv, _args.override.list, &_paramsPath)) {
    cerr << "ERROR - " << _progName << ": cannot load TDRP parameters"
         << endl;
    OK = FALSE;
  }

}

//////////////////////////////////////////////////
// destructor

MdvSim::~MdvSim()
{
  // unregister in procmap
  if (_procmapRegistered) {
    PMU_auto_unregister();
  }
}

//////////////////////////
// main run method

int MdvSim::Run()
{

  // check params and input files
  
  if (_validateParams() || _resolveInputs()) {
    return -1;
  }

  // initialize procmap registration
  
  PMU_auto_init(_progName.c_str(), _params.instance,
                PROCMAP_REGISTER_INTERVAL);
  _procmapRegistered = true;
  
  PMU_auto_register("Starting replay");

  // run the simulation
  
  return _runCycles();

}

///////////////////////////////////////////////////////////////////////
// check the parameters make sense

int MdvSim::_validateParams() const
{
  bool valid = true;
  if (!std::isfinite(_params.replay_rate) || _params.replay_rate <= 0.0) {
    cerr << "ERROR - replay_rate must be finite and greater than zero"
         << endl;
    valid = false;
  }
  if (!std::isfinite(_params.delivery_delay_secs)) {
    cerr << "ERROR - delivery_delay_secs must be finite" << endl;
    valid = false;
  }
  if (_params.output_time_mode == Params::ARCHIVE_TIMES &&
      _params.repeat_replay) {
    cerr << "ERROR - repeat_replay cannot be used with "
         << "output_time_mode = ARCHIVE_TIMES: a repeat would publish "
         << "the same data times again" << endl;
    valid = false;
  }
  if (_params.repeat_replay && _params.inter_cycle_gap_secs < 1) {
    cerr << "ERROR - inter_cycle_gap_secs must be at least one when "
         << "repeat_replay is enabled" << endl;
    valid = false;
  }
  if (strlen(_params.output_dir) == 0) {
    cerr << "ERROR - output_dir may not be empty" << endl;
    valid = false;
  }
  const string output(_params.output_dir);
  if (output.find("::") != string::npos ||
      output.find("://") != string::npos) {
    cerr << "ERROR - phase one requires a local output directory: "
         << output << endl;
    valid = false;
  }
  return valid ? 0 : -1;
}

////////////////////////////////////////////////////////////////////
// get input file list

int MdvSim::_collectCandidates(vector<InputFile> &candidates) const
{
  if (_params.input_mode == Params::FILE_LIST) {
    vector<string> paths;
    for (int ii = 0; ii < _params.input_file_paths_n; ++ii) {
      paths.push_back(_params._input_file_paths[ii]);
    }
    paths.insert(paths.end(), _args.inputFileList.begin(),
                 _args.inputFileList.end());
    if (paths.empty()) {
      cerr << "ERROR - FILE_LIST mode requires input_file_paths or -f"
           << endl;
      return -1;
    }
    for (size_t ii = 0; ii < paths.size(); ++ii) {
      InputFile input = {};
      input.selector = InputFile::PATH;
      input.path = _canonicalPath(paths[ii]);
      input.tieKey = input.path;
      candidates.push_back(input);
    }
    return 0;
  }

  time_t startTime = _args.startTime;
  time_t endTime = _args.endTime;
  if (!_args.startTimeSet) {
    startTime = DateTime::parseDateTime(_params.archive_start_time);
  }
  if (!_args.endTimeSet) {
    endTime = DateTime::parseDateTime(_params.archive_end_time);
  }
  if (startTime == DateTime::NEVER || endTime == DateTime::NEVER ||
      endTime < startTime) {
    cerr << "ERROR - invalid inclusive archive time range" << endl;
    return -1;
  }

  DsMdvx timeList;
  if (_params.input_data_type == Params::FORECAST) {
    timeList.setTimeListModeGenPlusForecasts(_params.input_url,
                                             startTime, endTime);
  } else {
    timeList.setTimeListModeValid(_params.input_url, startTime, endTime);
  }
  if (timeList.compileTimeList()) {
    cerr << "ERROR - cannot compile MDV archive time list: "
         << _params.input_url << endl;
    cerr << timeList.getErrStr() << endl;
    return -1;
  }

  if (_params.input_data_type == Params::FORECAST) {
    const vector<time_t> &genTimes = timeList.getGenTimes();
    const vector<vector<time_t> > &forecastTimes =
        timeList.getForecastTimesArray();
    if (genTimes.size() != forecastTimes.size()) {
      cerr << "ERROR - forecast generation and valid-time arrays differ"
           << endl;
      return -1;
    }
    for (size_t igen = 0; igen < genTimes.size(); ++igen) {
      for (size_t ival = 0; ival < forecastTimes[igen].size(); ++ival) {
        InputFile input = {};
        input.selector = InputFile::FORECAST_TIME;
        input.genTime = genTimes[igen];
        input.validTime = forecastTimes[igen][ival];
        input.leadTime = (int) (input.validTime - input.genTime);
        ostringstream key;
        key << input.genTime << ":" << input.leadTime;
        input.tieKey = key.str();
        candidates.push_back(input);
      }
    }
  } else {
    const vector<time_t> &validTimes = timeList.getTimeList();
    for (size_t ii = 0; ii < validTimes.size(); ++ii) {
      InputFile input = {};
      input.selector = InputFile::VALID_TIME;
      input.validTime = validTimes[ii];
      ostringstream key;
      key << input.validTime;
      input.tieKey = key.str();
      candidates.push_back(input);
    }
  }

  if (candidates.empty()) {
    cerr << "ERROR - no MDV inputs found in the archive range" << endl;
    return -1;
  }
  return 0;
}

//////////////////////////////////////////////////////////
// check input files are valid

int MdvSim::_resolveInputs()
{
  
  vector<InputFile> candidates;
  if (_collectCandidates(candidates)) {
    return -1;
  }

  // Mdvx::writeToDir() expands a relative output_dir with
  // $RAP_DATA_DIR or $DATA_DIR. Use the same expanded dir everywhere
  // (directory creation, the separation check, _latest_data_info and
  // the copy path), so they all refer to the dir the files go to.
  RapDataDir.fillPath(_params.output_dir, _outputDir);
  if (RadxPath::makeDirRecurse(_outputDir.c_str())) {
    cerr << "ERROR - cannot create output directory: "
         << _outputDir << ": " << strerror(errno) << endl;
    return -1;
  }
  const string canonicalOutput = _canonicalPath(_outputDir);
  if (_params.input_mode == Params::ARCHIVE) {
    const string inputUrl(_params.input_url);
    if (inputUrl.find("::") == string::npos &&
        inputUrl.find("://") == string::npos) {
      const string canonicalInput = _canonicalPath(inputUrl);
      if (canonicalInput == canonicalOutput ||
          canonicalInput.find(canonicalOutput + "/") == 0 ||
          canonicalOutput.find(canonicalInput + "/") == 0) {
        cerr << "ERROR - archive input and output trees must be separate: "
             << canonicalInput << " and " << canonicalOutput << endl;
        return -1;
      }
    }
  }

  set<string> seen;
  int nErrors = 0;
  for (size_t ii = 0; ii < candidates.size(); ++ii) {
    InputFile input = candidates[ii];
    if (_inspectInput(input)) {
      ++nErrors;
      if (!_params.continue_on_input_error) {
        return -1;
      }
      continue;
    }
    if (!seen.insert(input.tieKey).second) {
      if (_params.debug) {
        cerr << "WARNING - ignoring duplicate input: "
             << input.tieKey << endl;
      }
      continue;
    }
    if (input.selector == InputFile::PATH) {
      const string inputDir =
          _canonicalPath(RadxPath(input.path).getDirectory());
      if (inputDir == canonicalOutput ||
          inputDir.find(canonicalOutput + "/") == 0 ||
          canonicalOutput.find(inputDir + "/") == 0) {
        cerr << "ERROR - input and output directories must be separate: "
             << inputDir << " and " << canonicalOutput << endl;
        return -1;
      }
    }
    _inputs.push_back(input);
  }

  if (_inputs.empty()) {
    cerr << "ERROR - no valid MDV inputs were resolved" << endl;
    return -1;
  }

  sort(_inputs.begin(), _inputs.end(), _inputLess);
  _archiveStart = _inputs.front().scheduleTime;
  _archiveEnd = _inputs.front().scheduleTime;
  for (size_t ii = 1; ii < _inputs.size(); ++ii) {
    _archiveStart = min(_archiveStart, _inputs[ii].scheduleTime);
    _archiveEnd = max(_archiveEnd, _inputs[ii].scheduleTime);
  }

  if (_params.debug) {
    cerr << "Resolved " << _inputs.size() << " MDV inputs" << endl;
    if (nErrors > 0) {
      cerr << "Skipped " << nErrors << " invalid inputs" << endl;
    }
    cerr << "Replay span: " << DateTime::str(_archiveStart)
         << " to " << DateTime::str(_archiveEnd) << endl;
  }
  return 0;
}

////////////////////////////////////////////
// check input files

int MdvSim::_inspectInput(InputFile &input) const
{

  // Read the headers only: every input is inspected at startup, and
  // reading whole volumes here would multiply the startup time for
  // large files.

  DsMdvx mdvx;
  if (_readInput(input, mdvx, true)) {
    return -1;
  }

  const Mdvx::master_header_t &mhdr = mdvx.getMasterHeaderFile();
  if (mhdr.n_fields < 1 || mdvx.getNFieldsFile() < 1) {
    cerr << "ERROR - MDV input contains no fields: "
         << mdvx.getPathInUse() << endl;
    return -1;
  }

  const bool headerForecast =
      mhdr.data_collection_type == Mdvx::DATA_FORECAST ||
      mhdr.data_collection_type == Mdvx::DATA_EXTRAPOLATED;
  const bool expectForecast =
      _params.input_data_type == Params::FORECAST;
  if (headerForecast != expectForecast) {
    cerr << "ERROR - input data type does not match input_data_type: "
         << mdvx.getPathInUse() << endl;
    return -1;
  }

  input.scheduleTime = expectForecast ? mhdr.time_gen : mhdr.time_centroid;
  if (input.scheduleTime <= 0) {
    cerr << "ERROR - input has no usable scheduling time: "
         << mdvx.getPathInUse() << endl;
    return -1;
  }
  input.forecastDelta = mhdr.forecast_delta;
  if (input.forecastDelta == 0 && expectForecast) {
    input.forecastDelta = mdvx.getFieldHeaderFile(0).forecast_delta;
  }
  // NCF inputs are normally converted to the MDV in-memory representation on
  // read, so the internal format cannot identify their on-disk format.
  input.sourceFormat = Mdvx::isNcfFile(mdvx.getPathInUse()) ?
                       (int) Mdvx::FORMAT_NCF :
                       (int) Mdvx::FORMAT_MDV;
  if (_params.debug) {
    cerr << "Input format: "
         << Mdvx::format2Str((Mdvx::mdv_format_t) input.sourceFormat)
         << ", path: " << mdvx.getPathInUse() << endl;
  }
  if (_params.output_format == Params::PRESERVE_INPUT &&
      input.sourceFormat != (int) Mdvx::FORMAT_MDV &&
      input.sourceFormat != (int) Mdvx::FORMAT_NCF) {
    cerr << "ERROR - PRESERVE_INPUT supports MDV and NCF inputs only: "
         << mdvx.getPathInUse() << endl;
    return -1;
  }

  const string pathInUse = mdvx.getPathInUse();
  if (!pathInUse.empty()) {
    input.path = _canonicalPath(pathInUse);
    input.tieKey = input.path;
  }
  if (input.tieKey.empty()) {
    ostringstream key;
    key << input.scheduleTime << ":" << input.forecastDelta;
    input.tieKey = key.str();
  }

  if (expectForecast) {
    const Mdvx::field_header_t &fhdr = mdvx.getFieldHeaderFile(0);
    if (fhdr.forecast_time <= 0) {
      cerr << "ERROR - forecast input has no field forecast_time: "
           << mdvx.getPathInUse() << endl;
      return -1;
    }
    if (fhdr.forecast_delta != fhdr.forecast_time - mhdr.time_gen &&
        _params.debug) {
      cerr << "WARNING - forecast_delta differs from forecast_time - "
           << "time_gen in: " << mdvx.getPathInUse() << endl;
    }
  }
  return 0;
}

////////////////////////////////////////////////////////////////
// read MDV file

int MdvSim::_readInput(const InputFile &input, DsMdvx &mdvx,
                       bool headersOnly) const
{
  if (_params.debug) {
    mdvx.setDebug(true);
  }
  if (input.selector == InputFile::PATH) {
    mdvx.setReadPath(input.path);
  } else if (input.selector == InputFile::FORECAST_TIME) {
    mdvx.setReadTime(Mdvx::READ_SPECIFIED_FORECAST,
                     _params.input_url, 0,
                     input.genTime, input.leadTime);
  } else {
    mdvx.setReadTime(Mdvx::READ_CLOSEST,
                     _params.input_url, 0, input.validTime);
  }

  const int iret = headersOnly ? mdvx.readAllHeaders() : mdvx.readVolume();
  if (iret) {
    cerr << "ERROR - cannot read MDV input: " << input.tieKey << endl;
    cerr << mdvx.getErrStr() << endl;
    return -1;
  }
  return 0;
}

///////////////////////////////////////////////////////////
// get scheduled time for file in cycle

time_t MdvSim::_mappedSchedule(const InputFile &input,
                               time_t dataCycleStart) const
{
  if (_params.output_time_mode == Params::ARCHIVE_TIMES) {
    return input.scheduleTime + _params.time_offset_secs;
  }
  const double scaled =
      (input.scheduleTime - _archiveStart) / _params.replay_rate;
  return dataCycleStart + (time_t) llround(scaled);
}

//////////////////////////////////////////////////////////////////
// check next cycle

int MdvSim::_preflightCycle(time_t dataCycleStart) const
{
  set<string> outputKeys;
  for (size_t ii = 0; ii < _inputs.size(); ++ii) {
    const InputFile &input = _inputs[ii];
    const time_t mapped = _mappedSchedule(input, dataCycleStart);
    ostringstream key;
    if (_params.input_data_type == Params::FORECAST) {
      key << "F:" << mapped << ":" << input.forecastDelta;
    } else {
      key << "V:" << mapped;
    }
    if (!outputKeys.insert(key.str()).second) {
      cerr << "ERROR - replay_rate maps multiple inputs to MDV output key "
           << key.str() << endl;
      cerr << "  Reduce replay_rate to preserve one-second path uniqueness."
           << endl;
      return -1;
    }
  }
  return 0;
}

////////////////////////////////////////////////////////////
// run through file cycles, repeatedly

int MdvSim::_runCycles()
{
  time_t dataCycleStart = time(NULL) + _params.time_offset_secs;
  double deadlineCycleStart =
      _monotonicNow() + _params.delivery_delay_secs;

  do {
    if (_preflightCycle(dataCycleStart)) {
      return -1;
    }
    if (_runCycle(dataCycleStart, deadlineCycleStart)) {
      return _stopRequested ? 0 : -1;
    }
    if (!_params.repeat_replay || _stopRequested) {
      break;
    }

    const double scaledDuration =
        (_archiveEnd - _archiveStart) / _params.replay_rate;
    const time_t finalMapped = dataCycleStart +
        (time_t) llround(scaledDuration);
    dataCycleStart = finalMapped + _params.inter_cycle_gap_secs;
    const double finalDeadline = deadlineCycleStart + scaledDuration;
    deadlineCycleStart = max(finalDeadline, _monotonicNow()) +
                         _params.inter_cycle_gap_secs;
  } while (!_stopRequested);

  return 0;
}

/////////////////////////////////////////////////////////////////////
// run through one cycle of files

int MdvSim::_runCycle(time_t dataCycleStart, double deadlineCycleStart)
{
  for (size_t ii = 0; ii < _inputs.size() && !_stopRequested; ++ii) {
    const InputFile &input = _inputs[ii];
    const time_t mapped = _mappedSchedule(input, dataCycleStart);
    const double deadline = deadlineCycleStart +
        (input.scheduleTime - _archiveStart) / _params.replay_rate;

    if (_copiesNcf(input)) {
      // Prepare the retimed copy before the wait, under a temporary
      // name, so that only the rename and _latest_data_info remain at
      // the deadline. The temporary file is removed if the replay is
      // stopped first.
      string tmpPath, outputPath;
      PMU_auto_register("Copying input product");
      const double copyStart = _monotonicNow();
      if (_prepareNcfCopy(input, mapped, tmpPath, outputPath)) {
        // as for a failed read: the input may be unreadable
        if (_params.continue_on_input_error) {
          continue;
        }
        return -1;
      }
      if (_params.debug) {
        cerr << "Copied and retimed " << input.path << " in "
             << _monotonicNow() - copyStart << " s" << endl;
      }
      if (_waitUntil(deadline, "Waiting for product time") ||
          _stopRequested) {
        unlink(tmpPath.c_str());
        return _stopRequested ? 0 : -1;
      }
      if (_commitNcfCopy(input, mapped, tmpPath, outputPath)) {
        return -1;
      }
      continue;
    }

    DsMdvx mdvx;
    PMU_auto_register("Reading input product");
    if (_readInput(input, mdvx)) {
      if (_params.continue_on_input_error) {
        continue;
      }
      return -1;
    }

    if (_retime(mdvx, mapped)) {
      return -1;
    }
    if (_waitUntil(deadline, "Waiting for product time")) {
      return -1;
    }
    if (_stopRequested) {
      return 0;
    }
    if (_publish(mdvx, input)) {
      return -1;
    }
  }
  return 0;
}

////////////////////////////////////////////////////////////////
// modify times in MDV object

int MdvSim::_retime(DsMdvx &mdvx, time_t mappedSchedule) const
{
  Mdvx::master_header_t mhdr = mdvx.getMasterHeader();
  const time_t sourceSchedule =
      _params.input_data_type == Params::FORECAST ?
      mhdr.time_gen : mhdr.time_centroid;
  const int64_t offset = (int64_t) mappedSchedule - sourceSchedule;

  // For non-forecast data, time_gen is usually when the product was
  // made, not a data time; shifting it by the replay offset can put it
  // far in the future (past 2038 for old data in WALL_CLOCK mode,
  // which MDV format cannot store). Shift it only when it is the data
  // time.
  if (mhdr.time_gen != 0 &&
      (_params.input_data_type == Params::FORECAST ||
       mhdr.time_gen == mhdr.time_centroid)) {
    mhdr.time_gen += offset;
  }
  if (mhdr.time_begin != 0) mhdr.time_begin += offset;
  if (mhdr.time_end != 0) mhdr.time_end += offset;
  if (mhdr.time_centroid != 0) mhdr.time_centroid += offset;
  if (mhdr.time_expire != 0) mhdr.time_expire += offset;
  if (mhdr.forecast_time != 0) mhdr.forecast_time += offset;

  Mdvx::field_header_t firstField = {};
  bool haveFirstField = false;
  for (int ifld = 0; ifld < mhdr.n_fields; ++ifld) {
    MdvxField *field = mdvx.getFieldByNum(ifld);
    if (field == NULL) {
      cerr << "ERROR - missing field " << ifld << " during retime" << endl;
      return -1;
    }
    Mdvx::field_header_t fhdr = field->getFieldHeader();
    if (fhdr.forecast_time != 0) {
      fhdr.forecast_time += offset;
    }
    field->setFieldHeader(fhdr);
    if (!haveFirstField) {
      firstField = fhdr;
      haveFirstField = true;
    }
  }

  // Mdvx caches the first field's forecast values in the master header.
  // Update both copies so updateMasterHeader() cannot retain stale input time.
  if (haveFirstField && firstField.forecast_time != 0) {
    mhdr.forecast_time = firstField.forecast_time;
    mhdr.forecast_delta = firstField.forecast_delta;
  }
  mdvx.setMasterHeader(mhdr);
  return 0;
}

////////////////////////////////////////////////////////////
// wait before writing next file

int MdvSim::_waitUntil(double deadline, const string &activity)
{

  while (!_stopRequested) {
    const double remaining = deadline - _monotonicNow();
    if (remaining <= 0.0) {
      // Falling behind the replay clock means the reader of the feed
      // sees the data later, and closer together, than the replay
      // rate says: always report it when it is more than a moment.
      if (remaining < -_lateWarnSecs) {
        cerr << "WARNING - " << _progName << ": replay is late by "
             << -remaining << " s; products cannot be prepared as fast "
             << "as replay_rate requires" << endl;
      } else if (_params.debug >= Params::DEBUG_VERBOSE &&
                 remaining < -0.001) {
        cerr << "Replay deadline late by " << -remaining << " seconds"
             << endl;
      }
      return 0;
    }

    PMU_auto_register(activity.c_str());
    const double chunk = min(remaining, 1.0);
    struct timespec request;
    request.tv_sec = (time_t) chunk;
    request.tv_nsec = (long) ((chunk - request.tv_sec) * 1.0e9);
    while (nanosleep(&request, &request) && errno == EINTR &&
           !_stopRequested) {
      // Resume only the unslept portion; the outer loop owns the deadline.
    }
  }
  return -1;
}

////////////////////////////////////////////////////////////////
// write the files

int MdvSim::_publish(DsMdvx &mdvx, const InputFile &input)
{
  PMU_auto_register("Writing output product");
  mdvx.setAppName(_progName);
  mdvx.clearWriteLdataInfo();
  if (_params.input_data_type == Params::FORECAST) {
    mdvx.setWriteAsForecast();
  } else {
    mdvx.clearWriteAsForecast();
  }
  if (_params.write_using_extended_paths) {
    mdvx.setWriteUsingExtendedPath();
  } else {
    mdvx.clearWriteUsingExtendedPath();
  }
  if (_params.append_year_dir_to_output_dir) {
    mdvx.setWriteAddYearSubdir();
  } else {
    mdvx.clearWriteAddYearSubdir();
  }

  Mdvx::mdv_format_t outputFormat =
      (Mdvx::mdv_format_t) input.sourceFormat;
  if (_params.output_format == Params::OUTPUT_MDV) {
    outputFormat = Mdvx::FORMAT_MDV;
  } else if (_params.output_format == Params::OUTPUT_NCF) {
    outputFormat = Mdvx::FORMAT_NCF;
  }
  mdvx.setWriteFormat(outputFormat);

  // Mdvx consults MDV_WRITE_FORMAT immediately before every local write and
  // otherwise resets the format to NCF. MdvSim is deliberately single
  // threaded, so setting this process-wide directive per product safely
  // supports PRESERVE_INPUT even when a file list contains both formats.

  const char *formatEnv = outputFormat == Mdvx::FORMAT_MDV ?
                          "FORMAT_MDV" : "FORMAT_NCF";
  if (setenv("MDV_WRITE_FORMAT", formatEnv, 1)) {
    cerr << "ERROR - cannot select output format: " << strerror(errno)
         << endl;
    return -1;
  }

  if (_params.debug) {
    cerr << "Output format: " << Mdvx::format2Str(mdvx.getWriteFormat())
         << ", uncompressed MDV bytes: " << mdvx.getWriteLen32()
         << endl;
  }

  if (mdvx.writeToDir(_outputDir)) {
    cerr << "ERROR - cannot publish MDV product to: "
         << _outputDir << endl;
    cerr << mdvx.getErrStr() << endl;
    return -1;
  }

  // writeToDir() has atomically renamed the data file. Publish DsLdataInfo
  // afterward so DataMapper and readers only observe committed products.
  const string outputPath = mdvx.getPathInUse();
  const Mdvx::master_header_t &mhdr = mdvx.getMasterHeader();
  const time_t latestTime =
      _params.input_data_type == Params::FORECAST ?
      mhdr.time_gen : mhdr.time_centroid;
  return _writeLatest(outputPath, latestTime, mdvx.getForecastLeadSecs());
}

////////////////////////////////////////////////////////////////
// write _latest_data_info for a published file

int MdvSim::_writeLatest(const string &outputPath, time_t latestTime,
                         int forecastDelta) const
{
  string relativePath;
  RadxPath::stripDir(_outputDir, outputPath, relativePath);
  RadxPath path(outputPath);
  DsLdataInfo latest(_outputDir);
  if (_params.debug >= Params::DEBUG_VERBOSE) {
    latest.setDebug(true);
  }
  latest.setRelDataPath(relativePath);
  latest.setDataFileExt(path.getExt());
  latest.setDataType(path.getExt());
  latest.setWriter(_progName);
  if (_params.input_data_type == Params::FORECAST) {
    latest.setIsFcast();
    latest.setLeadTime(forecastDelta);
  }
  if (latest.write(latestTime)) {
    cerr << "ERROR - data file was published, but _latest_data_info failed: "
         << outputPath << endl;
    return -1;
  }

  if (_params.debug) {
    cerr << "Published: " << outputPath << endl;
  }
  return 0;
}

////////////////////////////////////////////////////////////////
// Does this input take the copy path? NCF input, written as NCF.

bool MdvSim::_copiesNcf(const InputFile &input) const
{
  return _params.copy_ncf_inputs &&
         input.sourceFormat == (int) Mdvx::FORMAT_NCF &&
         _params.output_format != Params::OUTPUT_MDV &&
         !input.path.empty();
}

////////////////////////////////////////////////////////////////
// Output file name, relative to output_dir, for a product with the
// given (output) schedule time: the valid time, or the generation time
// for forecast data. This follows Mdvx::_computeOutputPath() for NCF
// files, so the copy path names files as the Mdvx write path does.

string MdvSim::_outputName(time_t scheduleTime, int forecastDelta) const
{
  const DateTime tt(scheduleTime);
  char base[1024];
  if (_params.input_data_type == Params::FORECAST) {
    const char *leadFmt = forecastDelta < 0 ? "%.7d" : "%.8d";
    char lead[32];
    snprintf(lead, sizeof(lead), leadFmt, forecastDelta);
    if (_params.write_using_extended_paths) {
      snprintf(base, sizeof(base),
               "%.4d%.2d%.2d/g_%.2d%.2d%.2d/"
               "%.4d%.2d%.2d_g_%.2d%.2d%.2d_f_%s",
               tt.getYear(), tt.getMonth(), tt.getDay(),
               tt.getHour(), tt.getMin(), tt.getSec(),
               tt.getYear(), tt.getMonth(), tt.getDay(),
               tt.getHour(), tt.getMin(), tt.getSec(), lead);
    } else {
      snprintf(base, sizeof(base), "%.4d%.2d%.2d/g_%.2d%.2d%.2d/f_%s",
               tt.getYear(), tt.getMonth(), tt.getDay(),
               tt.getHour(), tt.getMin(), tt.getSec(), lead);
    }
  } else {
    if (_params.write_using_extended_paths) {
      snprintf(base, sizeof(base), "%.4d%.2d%.2d/%.4d%.2d%.2d_%.2d%.2d%.2d",
               tt.getYear(), tt.getMonth(), tt.getDay(),
               tt.getYear(), tt.getMonth(), tt.getDay(),
               tt.getHour(), tt.getMin(), tt.getSec());
    } else {
      snprintf(base, sizeof(base), "%.4d%.2d%.2d/%.2d%.2d%.2d",
               tt.getYear(), tt.getMonth(), tt.getDay(),
               tt.getHour(), tt.getMin(), tt.getSec());
    }
  }
  string name;
  if (_params.append_year_dir_to_output_dir) {
    char year[16];
    snprintf(year, sizeof(year), "%.4d/", tt.getYear());
    name += year;
  }
  name += base;
  name += ".mdv.cf.nc";
  return name;
}

////////////////////////////////////////////////////////////////
// Copy an NCF input to a temporary file next to its output path, and
// retime the copy. The temporary name comes from Path::computeTmpPath(),
// as for Mdvx writes, so _commitNcfCopy() can rename it into place
// atomically. On failure nothing is left behind.

int MdvSim::_prepareNcfCopy(const InputFile &input, time_t mappedSchedule,
                            string &tmpPath, string &outputPath) const
{
  const int64_t offset = (int64_t) mappedSchedule - input.scheduleTime;
  outputPath = _outputDir + "/" +
      _outputName(mappedSchedule, input.forecastDelta);

  Path opath(outputPath);
  if (RadxPath::makeDirRecurse(opath.getDirectory().c_str())) {
    cerr << "ERROR - cannot create output directory: "
         << opath.getDirectory() << ": " << strerror(errno) << endl;
    return -1;
  }
  tmpPath = opath.computeTmpPath();

  std::error_code ec;
  std::filesystem::copy_file(input.path, tmpPath,
                             std::filesystem::copy_options::overwrite_existing,
                             ec);
  if (ec) {
    cerr << "ERROR - cannot copy " << input.path << " to " << tmpPath
         << ": " << ec.message() << endl;
    unlink(tmpPath.c_str());
    return -1;
  }
  if (_retimeNcfFile(tmpPath, offset)) {
    cerr << "ERROR - cannot change the times in the copy of "
         << input.path << endl;
    unlink(tmpPath.c_str());
    return -1;
  }
  return 0;
}

////////////////////////////////////////////////////////////////
// Rename a prepared copy into place, then write _latest_data_info,
// so readers never see a partly written or unretimed file.

int MdvSim::_commitNcfCopy(const InputFile &input, time_t mappedSchedule,
                           const string &tmpPath, const string &outputPath)
{
  PMU_auto_register("Writing output product");
  if (rename(tmpPath.c_str(), outputPath.c_str())) {
    cerr << "ERROR - cannot rename " << tmpPath << " to " << outputPath
         << ": " << strerror(errno) << endl;
    unlink(tmpPath.c_str());
    return -1;
  }
  return _writeLatest(outputPath, mappedSchedule, input.forecastDelta);
}

namespace {

// seconds per unit of a CF time units string "<unit> since <epoch>",
// or 0 if the units are not a time since an epoch
double secsPerTimeUnit(const string &units)
{
  const size_t since = units.find(" since ");
  if (since == string::npos) {
    return 0.0;
  }
  const string unit = units.substr(0, since);
  if (unit == "seconds" || unit == "second" || unit == "secs" ||
      unit == "sec" || unit == "s") {
    return 1.0;
  }
  if (unit == "minutes" || unit == "minute" || unit == "mins" ||
      unit == "min") {
    return 60.0;
  }
  if (unit == "hours" || unit == "hour" || unit == "hrs" || unit == "hr" ||
      unit == "h") {
    return 3600.0;
  }
  if (unit == "days" || unit == "day" || unit == "d") {
    return 86400.0;
  }
  return 0.0;
}

// text attribute, or "" if absent or not text
string textAtt(int ncid, int varid, const char *name)
{
  nc_type type;
  size_t len;
  if (nc_inq_att(ncid, varid, name, &type, &len) != NC_NOERR ||
      type != NC_CHAR) {
    return "";
  }
  string text(len, '\0');
  if (len > 0 && nc_get_att_text(ncid, varid, name, &text[0]) != NC_NOERR) {
    return "";
  }
  return text.c_str();
}

// is the text an ISO time as Mdv2NcfTrans writes it, YYYY-MM-DDThh:mm:ssZ?
bool isIsoTime(const string &text)
{
  return text.size() == 20 && text[4] == '-' && text[7] == '-' &&
         text[10] == 'T' && text[13] == ':' && text[16] == ':' &&
         text[19] == 'Z';
}

string isoTime(time_t tt)
{
  struct tm tms;
  gmtime_r(&tt, &tms);
  char text[32];
  strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &tms);
  return text;
}

} // namespace

////////////////////////////////////////////////////////////////
// Shift every time in an NCF file by offsetSecs, in place:
//
//  - every variable whose units are "<unit> since <epoch>": time,
//    start_time, stop_time, time_bounds, forecast_reference_time, and
//    any other time coordinate. Values equal to the fill value are
//    left alone. A time variable's "comment" holding its ISO time is
//    rewritten to match (only for single-valued variables);
//  - the MDV master header times kept as attributes of
//    mdv_master_header, nonzero ones only, with the same rule for
//    time_gen as _retime() for the in-memory path; mdv_time_written
//    is set to now.
//
// Lead times (forecast_period) are not times since an epoch, and are
// not changed. The Mdv NCF reader takes the master header attributes
// first and then the time variables, so both must be shifted alike.

int MdvSim::_retimeNcfFile(const string &path, int64_t offsetSecs) const
{
  int ncid;
  int status = nc_open(path.c_str(), NC_WRITE, &ncid);
  if (status != NC_NOERR) {
    cerr << "ERROR - cannot open " << path << ": " << nc_strerror(status)
         << endl;
    return -1;
  }

  int nvars = 0;
  nc_inq_nvars(ncid, &nvars);

  // time variables: shift the data; note the comments to rewrite

  vector<pair<int, time_t> > isoComments;
  for (int varid = 0; varid < nvars && status == NC_NOERR; ++varid) {
    const double perUnit =
        secsPerTimeUnit(textAtt(ncid, varid, NcfMdv::units));
    if (perUnit == 0.0) {
      continue;
    }
    int ndims = 0;
    nc_inq_varndims(ncid, varid, &ndims);
    vector<int> dimids(ndims > 0 ? ndims : 1);
    nc_inq_vardimid(ncid, varid, dimids.data());
    size_t nvals = 1;
    for (int idim = 0; idim < ndims; ++idim) {
      size_t len = 0;
      nc_inq_dimlen(ncid, dimids[idim], &len);
      nvals *= len;
    }
    if (nvals == 0) {
      continue;
    }
    int noFill = 0;
    double fill = NC_FILL_DOUBLE;
    nc_type type;
    nc_inq_vartype(ncid, varid, &type);
    if (type == NC_DOUBLE) {
      nc_inq_var_fill(ncid, varid, &noFill, &fill);
    } else if (nc_get_att_double(ncid, varid, "_FillValue", &fill) !=
               NC_NOERR) {
      noFill = 1;
    }
    vector<double> vals(nvals);
    status = nc_get_var_double(ncid, varid, vals.data());
    if (status != NC_NOERR) {
      break;
    }
    for (size_t ii = 0; ii < nvals; ++ii) {
      if (noFill || vals[ii] != fill) {
        vals[ii] += offsetSecs / perUnit;
      }
    }
    status = nc_put_var_double(ncid, varid, vals.data());
    if (nvals == 1 && perUnit == 1.0 && (noFill || vals[0] != fill) &&
        isIsoTime(textAtt(ncid, varid, NcfMdv::comment))) {
      isoComments.push_back(make_pair(varid, (time_t) llround(vals[0])));
    }
  }

  // attributes: in define mode, which netCDF-4 files also accept

  if (status == NC_NOERR) {
    status = nc_redef(ncid);
  }
  for (size_t ii = 0; ii < isoComments.size() && status == NC_NOERR; ++ii) {
    const string text = isoTime(isoComments[ii].second);
    status = nc_put_att_text(ncid, isoComments[ii].first, NcfMdv::comment,
                             text.size(), text.c_str());
  }
  int mhdrId;
  if (status == NC_NOERR &&
      nc_inq_varid(ncid, NcfMdv::mdv_master_header, &mhdrId) == NC_NOERR) {
    // time_gen of non-forecast data: as in _retime()
    double centroid = 0.0, gen = 0.0;
    nc_get_att_double(ncid, mhdrId, NcfMdv::mdv_time_centroid, &centroid);
    nc_get_att_double(ncid, mhdrId, NcfMdv::mdv_time_gen, &gen);
    const bool shiftGen = _params.input_data_type == Params::FORECAST ||
                          gen == centroid;
    const char *shifted[] = {
      NcfMdv::mdv_time_centroid,
      shiftGen ? NcfMdv::mdv_time_gen : NULL,
      NcfMdv::mdv_time_begin, NcfMdv::mdv_time_end,
      NcfMdv::mdv_time_expire, NcfMdv::mdv_forecast_time
    };
    for (size_t ii = 0; ii < sizeof(shifted) / sizeof(shifted[0]) &&
           status == NC_NOERR; ++ii) {
      nc_type type;
      size_t len;
      double val;
      if (shifted[ii] == NULL ||
          nc_inq_att(ncid, mhdrId, shifted[ii], &type, &len) != NC_NOERR ||
          len != 1 ||
          nc_get_att_double(ncid, mhdrId, shifted[ii], &val) != NC_NOERR ||
          val == 0.0) {
        continue;
      }
      val += offsetSecs;
      status = nc_put_att_double(ncid, mhdrId, shifted[ii], type, 1, &val);
    }
    nc_type type;
    size_t len;
    if (status == NC_NOERR &&
        nc_inq_att(ncid, mhdrId, NcfMdv::mdv_time_written, &type, &len) ==
        NC_NOERR && len == 1) {
      const double now = (double) time(NULL);
      status = nc_put_att_double(ncid, mhdrId, NcfMdv::mdv_time_written,
                                 type, 1, &now);
    }
  }
  if (status == NC_NOERR) {
    status = nc_enddef(ncid);
  }

  const int closeStatus = nc_close(ncid);
  if (status == NC_NOERR) {
    status = closeStatus;
  }
  if (status != NC_NOERR) {
    cerr << "ERROR - retiming " << path << ": " << nc_strerror(status)
         << endl;
    return -1;
  }
  return 0;
}

///////////////////////////////////////////////////////////////
// get monotonic clock time

double MdvSim::_monotonicNow()
{
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec + now.tv_nsec / 1.0e9;
}

///////////////////////////////////////////////////////////
// resolve the path, free of links etc

string MdvSim::_canonicalPath(const string &path)
{
  char resolved[PATH_MAX];
  if (realpath(path.c_str(), resolved) != NULL) {
    return resolved;
  }
  return path;
}

//////////////////////////////////////////////////////////////
// comparison for file path order

bool MdvSim::_inputLess(const InputFile &lhs, const InputFile &rhs)
{
  if (lhs.scheduleTime < rhs.scheduleTime) {
    return true;
  }
  if (lhs.scheduleTime > rhs.scheduleTime) {
    return false;
  }
  if (lhs.forecastDelta < rhs.forecastDelta) {
    return true;
  }
  if (lhs.forecastDelta > rhs.forecastDelta) {
    return false;
  }
  return lhs.tieKey < rhs.tieKey;
}
