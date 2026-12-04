#include "Analysis/SimPostprocessor.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Analysis/FullBestChi2DeduplicationAlgorithm.hpp"
#include "Analysis/IDeduplicationAlgorithm.hpp"
#include "Analysis/RandomDeduplicationAlgorithm.hpp"
#include "detail/FileHandle.hpp"

std::vector<std::string> SimPostprocessor::collectDataPaths(
    const Options &opt) const {
  std::cout << "Collecting data paths from\n" << opt.inPath << "\n";

  // Collect paths
  std::vector<std::string> paths;
  std::size_t idx = 0;
  for (const auto &entry :
       std::filesystem::recursive_directory_iterator(opt.inPath)) {
    if (!entry.is_regular_file() || entry.path().extension() != ".root") {
      continue;
    }
    paths.push_back(entry.path());
    idx++;
    if (idx > 2) {
      // break;
    }
  }
  std::sort(paths.begin(), paths.end());

  // Print debug info
  std::cout << "---------------------------------------------\n";
  std::cout << "All paths:\n";
  for (const auto &path : paths) {
    std::cout << path << "\n";
  }
  std::cout << "---------------------------------------------\n";
  return paths;
};

FileHandle SimPostprocessor::getInFileHandle(
    const std::string &treeName, const std::vector<std::string> &paths) {
  TFile *file = nullptr;
  TTree *dataTree = nullptr;
  TTree *selectionTree = nullptr;
  TChain *chainOwner = nullptr;
  if (paths.size() == 1) {
    file = new TFile(paths.at(0).c_str());
    dataTree = file->Get<TTree>(treeName.c_str());
    selectionTree = file->Get<TTree>(treeName.c_str());
  } else {
    chainOwner = new TChain(treeName.c_str());
    for (const auto &path : paths) {
      chainOwner->Add(path.c_str());
    }
    dataTree = dynamic_cast<TTree *>(chainOwner);
    selectionTree = dynamic_cast<TTree *>(chainOwner);
  }

  // Set event ID branch
  dataTree->SetBranchAddress("eventId", &m_eventId);
  if (dataTree->GetBranch("eventId") == nullptr) {
    throw std::invalid_argument("Missing eventId branch");
  }
  auto nEntries = static_cast<std::size_t>(dataTree->GetEntries());
  if (nEntries == 0) {
    throw std::invalid_argument("Empty data tree");
  }

  // Get event ranges
  std::cout << "Getting event ranges\n";
  std::vector<std::pair<std::uint32_t, std::uint32_t>> eventRanges;
  std::unordered_set<std::size_t> eventIds;
  dataTree->GetEntry(0);
  std::size_t currentEventId = m_eventId;
  std::size_t currentIdx = 0;
  for (std::size_t i = 0; i < nEntries - 1; i++) {
    dataTree->GetEntry(i);
    eventIds.insert(m_eventId);
    if (m_eventId != currentEventId) {
      eventRanges.push_back({currentIdx, i});
      currentIdx = i;
      currentEventId = m_eventId;
    }
    if (i % 100000 == 0) {
      std::cout << i << "/" << nEntries << "\n";
    }
  }

  // Check whether the last entry belongs
  // to the current event or starts a new one
  dataTree->GetEntry(nEntries - 1);
  eventIds.insert(m_eventId);
  if (m_eventId != currentEventId) {
    eventRanges.push_back({currentIdx, nEntries - 1});
    currentIdx = nEntries - 1;
  }
  eventRanges.push_back({currentIdx, nEntries});
  std::cout << "Entries " << nEntries << "\n";
  std::cout << "Unique event IDs " << eventIds.size() << "\n";
  std::cout << "Total ranges found " << eventRanges.size() << "\n";
  std::cout << "\n\n\n\n";
  // throw std::runtime_error("ERR");

  // Quadrupole triplet focuing energy
  dataTree->SetBranchAddress("quadTripletFocusingEnergy", &m_quadTripletFocusingEnergy);

  // Quadrupole triplet object z
  dataTree->SetBranchAddress("quadTripletObjectZ", &m_quadTripletObjectZ);

  // Quadrupole triplet image z
  dataTree->SetBranchAddress("quadTripletImageZ", &m_quadTripletImageZ);

  // Quadrupole triplet M12 transport matrix element
  dataTree->SetBranchAddress("quadTripletM12", &m_quadTripletM12);

  // Quadrupole triplet M34 transport matrix element
  dataTree->SetBranchAddress("quadTripletM34", &m_quadTripletM34);

  // Magnet configuration as seen by track
  dataTree->SetBranchAddress("quad1Grad", &m_quad1Grad);
  dataTree->SetBranchAddress("quad2Grad", &m_quad2Grad);
  dataTree->SetBranchAddress("quad3Grad", &m_quad3Grad);
  dataTree->SetBranchAddress("xCorrectorStrength", &m_xCorrectorStrength);
  dataTree->SetBranchAddress("dipoleStrength", &m_dipoleStrength);

  // True track hits in the surface frame
  dataTree->SetBranchAddress("trueTrackHitsLocal", &m_trueTrackHitsLocal);

  // True track hits in the global frame
  dataTree->SetBranchAddress("trueTrackHitsGlobal", &m_trueTrackHitsGlobal);

  // True track momentum on the surface in the track frame
  dataTree->SetBranchAddress("onSurfaceMomentumTruth",
                             &m_onSurfaceMomentumTruth);

  // Signal/background flag of the track's clusters
  dataTree->SetBranchAddress("isSignal", &m_isSignal);

  // Measurement hits in the surface frame
  dataTree->SetBranchAddress("trackHitsLocal", &m_trackHitsLocal);

  // Measurement hits in the global frame
  dataTree->SetBranchAddress("trackHitsGlobal", &m_trackHitsGlobal);

  // Direction measurements in the track frame
  dataTree->SetBranchAddress("onSurfaceTrackDirection",
                             &m_onSurfaceTrackDirection);

  // Covariances of the track hits
  dataTree->SetBranchAddress("trackHitCovs", &m_trackHitCovs);

  // Covariances of the track agnles
  dataTree->SetBranchAddress("trackAngleCovs", &m_trackAngleCovs);

  // Geometry ids of the track hits
  dataTree->SetBranchAddress("geometryIds", &m_geometryIds);

  // KF predicted track hits in the surface frame
  dataTree->SetBranchAddress("predictedTrackHitsLocal",
                             &m_predictedTrackHitsLocal);
  dataTree->SetBranchAddress("filteredTrackHitsLocal",
                             &m_filteredTrackHitsLocal);
  dataTree->SetBranchAddress("smoothedTrackHitsLocal",
                             &m_smoothedTrackHitsLocal);

  dataTree->SetBranchAddress("leaveOneOutTrackHitsLocal",
                             &m_leaveOneOutTrackHitsLocal);

  // KF predicted track hits in the global frame
  dataTree->SetBranchAddress("predictedTrackHitsGlobal",
                             &m_predictedTrackHitsGlobal);
  dataTree->SetBranchAddress("filteredTrackHitsGlobal",
                             &m_filteredTrackHitsGlobal);
  dataTree->SetBranchAddress("smoothedTrackHitsGlobal",
                             &m_smoothedTrackHitsGlobal);

  dataTree->SetBranchAddress("leaveOneOutTrackHitsGlobal",
                             &m_leaveOneOutTrackHitsGlobal);

  // KF predicted on surface momenta in the track frame
  dataTree->SetBranchAddress("predictedOnSurfaceMomentum",
                             &m_predictedOnSurfaceMomentum);
  dataTree->SetBranchAddress("filteredOnSurfaceMomentum",
                             &m_filteredOnSurfaceMomentum);
  dataTree->SetBranchAddress("smoothedOnSurfaceMomentum",
                             &m_smoothedOnSurfaceMomentum);

  // KF residuals with respect to the true hits
  dataTree->SetBranchAddress("truePredictedHitResiduals",
                             &m_truePredictedHitResiduals);
  dataTree->SetBranchAddress("trueFilteredHitResiduals",
                             &m_trueFilteredHitResiduals);
  dataTree->SetBranchAddress("trueSmoothedHitResiduals",
                             &m_trueSmoothedHitResiduals);

  dataTree->SetBranchAddress("truePredictedAngleResiduals",
                             &m_truePredictedAngleResiduals);
  dataTree->SetBranchAddress("trueFilteredAngleResiduals",
                             &m_trueFilteredAngleResiduals);
  dataTree->SetBranchAddress("trueSmoothedAngleResiduals",
                             &m_trueSmoothedAngleResiduals);

  dataTree->SetBranchAddress("trueLeaveOneOutHitResiduals",
                             &m_trueLeaveOneOutHitResiduals);
  dataTree->SetBranchAddress("trueLeaveOneOutAngleResiduals",
                             &m_trueLeaveOneOutAngleResiduals);

  // KF residuals with respect to the measurements
  dataTree->SetBranchAddress("predictedHitResiduals", &m_predictedHitResiduals);
  dataTree->SetBranchAddress("filteredHitResiduals", &m_filteredHitResiduals);
  dataTree->SetBranchAddress("smoothedHitResiduals", &m_smoothedHitResiduals);

  dataTree->SetBranchAddress("predictedAngleResiduals",
                             &m_predictedAngleResiduals);
  dataTree->SetBranchAddress("filteredAngleResiduals",
                             &m_filteredAngleResiduals);
  dataTree->SetBranchAddress("smoothedAngleResiduals",
                             &m_smoothedAngleResiduals);

  dataTree->SetBranchAddress("leaveOneOutHitResiduals",
                             &m_leaveOneOutHitResiduals);
  dataTree->SetBranchAddress("leaveOneOutAngleResiduals",
                             &m_leaveOneOutAngleResiduals);

  // KF pulls with respect to the true hits
  dataTree->SetBranchAddress("truePredictedHitPulls", &m_truePredictedHitPulls);
  dataTree->SetBranchAddress("trueFilteredHitPulls", &m_trueFilteredHitPulls);
  dataTree->SetBranchAddress("trueSmoothedHitPulls", &m_trueSmoothedHitPulls);

  dataTree->SetBranchAddress("truePredictedAnglePulls",
                             &m_truePredictedAnglePulls);
  dataTree->SetBranchAddress("trueFilteredAnglePulls",
                             &m_trueFilteredAnglePulls);
  dataTree->SetBranchAddress("trueSmoothedAnglePulls",
                             &m_trueSmoothedAnglePulls);

  dataTree->SetBranchAddress("trueLeaveOneOutHitPulls",
                             &m_trueLeaveOneOutHitPulls);
  dataTree->SetBranchAddress("trueLeaveOneOutAnglePulls",
                             &m_trueLeaveOneOutAnglePulls);

  // KF pulls with respect to the measurements
  dataTree->SetBranchAddress("predictedHitPulls", &m_predictedHitPulls);
  dataTree->SetBranchAddress("filteredHitPulls", &m_filteredHitPulls);
  dataTree->SetBranchAddress("smoothedHitPulls", &m_smoothedHitPulls);

  dataTree->SetBranchAddress("predictedAnglePulls", &m_predictedAnglePulls);
  dataTree->SetBranchAddress("filteredAnglePulls", &m_filteredAnglePulls);
  dataTree->SetBranchAddress("smoothedAnglePulls", &m_smoothedAnglePulls);

  dataTree->SetBranchAddress("leaveOneOutHitPulls", &m_leaveOneOutHitPulls);
  dataTree->SetBranchAddress("leaveOneOutAnglePulls", &m_leaveOneOutAnglePulls);

  // KF states covariances
  dataTree->SetBranchAddress("predictedTrackStateCovs",
                             &m_predictedTrackStateCovs);
  dataTree->SetBranchAddress("filteredTrackStateCovs",
                             &m_filteredTrackStateCovs);
  dataTree->SetBranchAddress("smoothedTrackStateCovs",
                             &m_smoothedTrackStateCovs);
  dataTree->SetBranchAddress("leaveOneOutTrackStateCovs",
                             &m_leaveOneOutTrackStateCovs);

  // Guessed bound track parameters
  dataTree->SetBranchAddress("boundTrackParametersGuess",
                             &m_boundTrackParametersGuess);
  dataTree->SetBranchAddress("boundTrackCovGuess", &m_boundTrackCovGuess);

  // Geometry ids (extra) of the track reference surfaces
  dataTree->SetBranchAddress("referenceSurfaceGeometryIds",
                             &m_referenceSurfaceGeometryIds);

  // Whether the track reached the reference surfaces
  dataTree->SetBranchAddress("referenceSurfaceReached",
                             &m_referenceSurfaceReached);

  // KF predicted bound track parameters at the reference surfaces
  dataTree->SetBranchAddress("boundTrackParametersEst",
                             &m_boundTrackParametersEst);
  dataTree->SetBranchAddress("boundTrackCovEst", &m_boundTrackCovEst);

  // True bound track parameters
  dataTree->SetBranchAddress("boundTrackParametersTruth",
                             &m_boundTrackParametersTruth);
  dataTree->SetBranchAddress("boundTrackCovTruth", &m_boundTrackCovTruth);

  // Initial guess of the momentum at the origin
  dataTree->SetBranchAddress("originMomentumGuess", &m_originMomentumGuess);

  // Initial guess of the vertex at the origin
  dataTree->SetBranchAddress("vertexGuess", &m_vertexGuess);

  // KF predicted momentum at the reference surfaces
  dataTree->SetBranchAddress("originMomentumEst", &m_originMomentumEst);

  // KF predicted vertex at the reference surfaces
  dataTree->SetBranchAddress("vertexEst", &m_vertexEst);

  // True momentum at the origin
  dataTree->SetBranchAddress("originMomentumTruth", &m_originMomentumTruth);

  // True vertex at the origin
  dataTree->SetBranchAddress("vertexTruth", &m_vertexTruth);

  // Chi2 of the track with respect ot the measurement
  dataTree->SetBranchAddress("chi2Predicted", &m_chi2Predicted);
  dataTree->SetBranchAddress("chi2Filtered", &m_chi2Filtered);
  dataTree->SetBranchAddress("chi2Smoothed", &m_chi2Smoothed);

  // Number of degrees of freedom of the track
  dataTree->SetBranchAddress("ndf", &m_ndf);

  // Track IDs of track states' sim clusters
  dataTree->SetBranchAddress("stateTrackId", &m_stateTrackId);
  dataTree->SetBranchAddress("stateParentTrackId", &m_stateParentTrackId);
  dataTree->SetBranchAddress("stateRunId", &m_stateRunId);

  // Track IDs of the track selected as the majority among the clusters' track
  // IDs
  dataTree->SetBranchAddress("trackId", &m_trackId);
  dataTree->SetBranchAddress("parentTrackId", &m_parentTrackId);
  dataTree->SetBranchAddress("runId", &m_runId);

  // True number of clusters in the track
  dataTree->SetBranchAddress("trueTrackSize", &m_trueTrackSize);

  // Number of captured clusters in the track
  dataTree->SetBranchAddress("capturedTrackSize", &m_capturedTrackSize);

  // PDG ID
  dataTree->SetBranchAddress("pdgId", &m_pdgId);

  // Charge
  dataTree->SetBranchAddress("charge", &m_charge);

  // HT cell intersections count
  dataTree->SetBranchAddress("xCount", &m_xCount);

  // Number of KF iterations until the q/p convergence
  dataTree->SetBranchAddress("nKFIterations", &m_nKFIterations);

  // Chi2 of the GX2 fit of the parameters estimation
  dataTree->SetBranchAddress("gx2fChi2", &m_gx2fChi2);

  // Set selection tree branches
  selectionTree->SetBranchAddress("xCorrectorStrength", &m_xCorrectorStrength);
  selectionTree->SetBranchAddress("dipoleStrength", &m_dipoleStrength);
  selectionTree->SetBranchAddress("trackHitsGlobal", &m_trackHitsGlobal);
  selectionTree->SetBranchAddress("chi2Smoothed", &m_chi2Smoothed);
  selectionTree->SetBranchAddress("geometryIds", &m_geometryIds);

  return {file, chainOwner, dataTree, selectionTree, eventRanges};
}

void SimPostprocessor::removeSharedClusters(const Options &opt) {
  std::vector<std::string> paths = opt.inPath.ends_with(".root")
                                       ? std::vector({opt.inPath})
                                       : collectDataPaths(opt);

  // Get data tree
  auto [inFile, inChain, dataTree, selectionTree, eventRanges] =
      getInFileHandle(opt.inDataTreeName, paths);
  std::size_t nRanges = eventRanges.size();

  // Initilize output file
  TFile *outFile = new TFile(opt.outDataPath.c_str(), "RECREATE");
  TTree *outTree = nullptr;
  outTree = dataTree->CloneTree(0);
  dataTree->CopyAddresses(outTree);

  // Remove cluster sharing
  std::size_t startIdx = opt.skip;
  std::size_t endIdx = std::min(opt.skip + opt.events, nRanges);

  std::unique_ptr<IDeduplicationAlgorithm> deduplicationAlgo = nullptr;
  switch (opt.deduplictionAlgo) {
    case DeduplictionAlgorithm::Random:
      deduplicationAlgo = std::make_unique<RandomDeduplicationAlgorithm>(
          selectionTree, m_trackHitsGlobal, m_geometryIds, opt.ipGeoId,
          opt.seed);
      break;
    case DeduplictionAlgorithm::FullBestChi2:
      deduplicationAlgo = std::make_unique<FullBestChi2DeduplicationAlgorithm>(
          selectionTree, &m_chi2Smoothed, m_trackHitsGlobal, m_geometryIds,
          opt.ipGeoId);
      break;
  }

  std::set<int> uniqueTrackIdxs =
      deduplicationAlgo->operator()(startIdx, endIdx, eventRanges);

  // Fill the tree
  for (int j : uniqueTrackIdxs) {
    dataTree->GetEntry(j);
    outTree->Fill();
  }

  outFile->Write();
  outFile->Close();
}

void SimPostprocessor::sampleMagnets(const Options &opt) {
  std::vector<std::string> paths = opt.inPath.ends_with(".root")
                                       ? std::vector({opt.inPath})
                                       : collectDataPaths(opt);

  // Get data tree
  auto [inFile, inChain, dataTree, selectionTree, eventRanges] =
      getInFileHandle(opt.inDataTreeName, paths);
  std::size_t nRanges = eventRanges.size();

  // Initilize output file
  TFile *outFile = new TFile(opt.outDataPath.c_str(), "RECREATE");
  TTree *outTree = nullptr;
  outTree = dataTree->CloneTree(0);
  dataTree->CopyAddresses(outTree);

  // Set up magnet ranges
  std::vector<std::pair<double, double>> dipoleRanges{
      {-0.23, -0.21}, {-0.21, -0.19}, {-0.18, -0.17}, {-0.16, -0.15}};

  std::vector<std::pair<double, double>> xcorRanges{
      {-0.054, -0.050}, {-0.018, -0.014}, {0.024, 0.027}, {0.027, 0.030}};

  // Count mag filed configurations
  std::unordered_map<std::size_t, std::set<int>> magnetMap;

  std::size_t startIdx = opt.skip;
  std::size_t endIdx = std::min(opt.skip + opt.events, nRanges);
  for (std::size_t i = startIdx; i < endIdx; i++) {
    auto [eventStartIdx, eventEndIdx] = eventRanges.at(i);

    for (int j = eventStartIdx; j < eventEndIdx; j++) {
      selectionTree->GetEntry(j);

      std::size_t magId = 0;
      for (std::size_t j = 0; j < dipoleRanges.size(); j++) {
        const auto &[low, high] = dipoleRanges.at(j);
        if (m_dipoleStrength >= low && m_dipoleStrength <= high) {
          magId = 10 * j;
        }
      }
      for (std::size_t j = 0; j < xcorRanges.size(); j++) {
        const auto &[low, high] = xcorRanges.at(j);
        if (m_xCorrectorStrength >= low && m_xCorrectorStrength <= high) {
          magId += j;
        }
      }

      magnetMap[magId].insert(j);
    }

    if (i % 1000 == 0) {
      std::cout << i << "/" << nRanges << "\n";
    }
  }

  std::size_t minSize = std::numeric_limits<std::size_t>::max();
  for (const auto &[magId, idxs] : magnetMap) {
    std::size_t currentSize = idxs.size();
    if (currentSize < minSize) {
      minSize = currentSize;
    }
  }

  // Fill the tree
  for (const auto &[magId, idxs] : magnetMap) {
    std::cout << magId << ": " << idxs.size() << "\n";
    std::size_t count = 0;
    for (int j : idxs) {
      dataTree->GetEntry(j);
      outTree->Fill();

      count++;
      if (count == minSize) {
        break;
      }
    }
    std::cout << count << "\n";
  }

  outFile->Write();
  outFile->Close();
}

void SimPostprocessor::testClusterSharing(const Options &opt) {
  std::vector<std::string> paths = opt.inPath.ends_with(".root")
                                       ? std::vector({opt.inPath})
                                       : collectDataPaths(opt);

  // Get data tree
  auto [inFile, inChain, dataTree, selectionTree, eventRanges] =
      getInFileHandle(opt.inDataTreeName, paths);
  std::size_t nRanges = eventRanges.size();

  std::size_t startIdx = opt.skip;
  std::size_t endIdx = std::min(opt.skip + opt.events, nRanges);
  for (std::size_t i = startIdx; i < endIdx; i++) {
    auto [eventStartIdx, eventEndIdx] = eventRanges.at(i);

    for (int j = eventStartIdx; j < static_cast<int>(eventEndIdx) - 1; j++) {
      selectionTree->GetEntry(j);
      auto hitsJ = *m_trackHitsGlobal;
      auto geoIdsJ = *m_geometryIds;
      for (int k = j + 1; k < static_cast<int>(eventEndIdx); k++) {
        selectionTree->GetEntry(k);
        auto hitsK = *m_trackHitsGlobal;
        auto geoIdsK = *m_geometryIds;
        for (std::size_t n = 0; n < hitsJ.size(); n++) {
          // Skip the IP measurement shared by all the tracks
          if (geoIdsJ.at(n) == opt.ipGeoId) {
            continue;
          }
          for (std::size_t m = 0; m < hitsK.size(); m++) {
            if (geoIdsK.at(m) == opt.ipGeoId) {
              continue;
            }
            if (hitsJ.at(n) == hitsK.at(m)) {
              throw std::runtime_error("Tracks at entries " +
                                       std::to_string(j) + " and " +
                                       std::to_string(k) + " share a cluster");
            }
          }
        }
      }
    }
    if (i % 1000 == 0) {
      std::cout << i << "/" << nRanges << "\n";
    }
  }
}
