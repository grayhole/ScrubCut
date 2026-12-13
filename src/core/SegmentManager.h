#pragma once

#include "util/Log.h"
#include "util/Types.h"
#include <vector>
#include <optional>
#include <algorithm>
#include <cstdio>
#include <cstdint>

class SegmentManager {
public:
    int AddSegment(double startSec, double endSec) {
        if (startSec > endSec) std::swap(startSec, endSec);
        int colorIndex = m_nextNameIndex;
        char nameBuf[8];
        snprintf(nameBuf, sizeof(nameBuf), "%03d", colorIndex + 1);
        m_segments.push_back({startSec, endSec, ExportMode::SourceFormat, 1.0, true, nameBuf, colorIndex, m_nextAddSeq++});
        m_nextNameIndex++;
        ++m_revision;
        int idx = static_cast<int>(m_segments.size()) - 1;
        LOG_INFO("AddSegment idx=%d t=%.3f-%.3fs name=%s", idx, startSec, endSec, nameBuf);
        return idx;
    }

    int AddFrame(double timeSec) {
        int colorIndex = m_nextNameIndex;
        char nameBuf[8];
        snprintf(nameBuf, sizeof(nameBuf), "%03d", colorIndex + 1);
        m_frames.push_back({timeSec, nameBuf, colorIndex, m_nextAddSeq++});
        m_nextNameIndex++;
        ++m_revision;
        int idx = static_cast<int>(m_frames.size()) - 1;
        LOG_INFO("AddFrame   idx=%d t=%.3fs name=%s", idx, timeSec, nameBuf);
        return idx;
    }

    void RemoveSegment(int index) {
        if (index >= 0 && index < static_cast<int>(m_segments.size())) {
            m_segments.erase(m_segments.begin() + index);
            ++m_revision;
        }
    }

    int AddExclusion(double startSec, double endSec) {
        if (startSec > endSec) std::swap(startSec, endSec);
        m_exclusions.push_back({startSec, endSec, m_nextAddSeq++});
        ++m_revision;
        int idx = static_cast<int>(m_exclusions.size()) - 1;
        LOG_INFO("AddExclusion idx=%d t=%.3f-%.3fs", idx, startSec, endSec);
        return idx;
    }

    void RemoveExclusion(int index) {
        if (index >= 0 && index < static_cast<int>(m_exclusions.size())) {
            m_exclusions.erase(m_exclusions.begin() + index);
            ++m_revision;
        }
    }

    void UpdateExclusion(int index, double startSec, double endSec) {
        if (index >= 0 && index < static_cast<int>(m_exclusions.size())) {
            if (startSec > endSec) std::swap(startSec, endSec);
            m_exclusions[index].startSec = startSec;
            m_exclusions[index].endSec = endSec;
            ++m_revision;
        }
    }

    void RemoveFrame(int index) {
        if (index >= 0 && index < static_cast<int>(m_frames.size())) {
            m_frames.erase(m_frames.begin() + index);
            ++m_revision;
        }
    }

    // Removes the most-recently-added mark of any type. No-op if empty.
    void RemoveLastMark() {
        enum Kind { None, Segment, Frame, Exclusion } kind = None;
        int idx = -1;
        uint64_t best = 0;
        auto consider = [&](Kind k, int i, uint64_t seq) {
            if (kind == None || seq > best) { kind = k; idx = i; best = seq; }
        };
        for (int i = 0; i < static_cast<int>(m_segments.size()); ++i) consider(Segment, i, m_segments[i].addSeq);
        for (int i = 0; i < static_cast<int>(m_frames.size()); ++i) consider(Frame, i, m_frames[i].addSeq);
        for (int i = 0; i < static_cast<int>(m_exclusions.size()); ++i) consider(Exclusion, i, m_exclusions[i].addSeq);
        if (kind == None) return;
        ++m_revision;
        switch (kind) {
            case Segment:
                LOG_INFO("RemoveLastMark kind=Segment idx=%d", idx);
                m_segments.erase(m_segments.begin() + idx);
                break;
            case Frame:
                LOG_INFO("RemoveLastMark kind=Frame idx=%d", idx);
                m_frames.erase(m_frames.begin() + idx);
                break;
            case Exclusion:
                LOG_INFO("RemoveLastMark kind=Exclusion idx=%d", idx);
                m_exclusions.erase(m_exclusions.begin() + idx);
                break;
            case None: break;
        }
    }

    void UpdateSegment(int index, double startSec, double endSec) {
        if (index >= 0 && index < static_cast<int>(m_segments.size())) {
            if (startSec > endSec) std::swap(startSec, endSec);
            m_segments[index].startSec = startSec;
            m_segments[index].endSec = endSec;
            ++m_revision;
        }
    }

    void UpdateFrame(int index, double timeSec) {
        if (index >= 0 && index < static_cast<int>(m_frames.size())) {
            m_frames[index].timeSec = timeSec;
            ++m_revision;
        }
    }

    void SetSegmentMode(int index, ExportMode mode) {
        if (index >= 0 && index < static_cast<int>(m_segments.size())) {
            m_segments[index].mode = mode;
            ++m_revision;
        }
    }

    void SetSegmentSpeed(int index, double speed) {
        if (index >= 0 && index < static_cast<int>(m_segments.size())) {
            m_segments[index].speed = speed;
            ++m_revision;
        }
    }

    void SetSegmentKeepAudio(int index, bool keepAudio) {
        if (index >= 0 && index < static_cast<int>(m_segments.size())) {
            m_segments[index].keepAudio = keepAudio;
            ++m_revision;
        }
    }

    void SetSegmentName(int index, const std::string& name) {
        if (index >= 0 && index < static_cast<int>(m_segments.size())) {
            m_segments[index].name = name;
            ++m_revision;
        }
    }

    void SetFrameName(int index, const std::string& name) {
        if (index >= 0 && index < static_cast<int>(m_frames.size())) {
            m_frames[index].name = name;
            ++m_revision;
        }
    }

    void Clear() {
        m_segments.clear();
        m_frames.clear();
        m_exclusions.clear();
        m_pendingMarkIn.reset();
        m_pendingExcludeIn.reset();
        m_nextNameIndex = 0;
        m_nextAddSeq = 0;
        ++m_revision;
    }

    // Replace all marks with a saved set (see RecentFiles). Name/color and
    // add-order counters continue past the restored marks so new marks get
    // fresh numbers and RemoveLastMark keeps working.
    void Restore(std::vector<TimeRange> segments, std::vector<FrameMark> frames,
                 std::vector<ExclusionRange> exclusions = {}) {
        Clear();
        m_segments = std::move(segments);
        m_frames = std::move(frames);
        m_exclusions = std::move(exclusions);
        for (const auto& e : m_exclusions)
            m_nextAddSeq = std::max(m_nextAddSeq, e.addSeq + 1);
        for (const auto& s : m_segments) {
            m_nextNameIndex = std::max(m_nextNameIndex, s.colorIndex + 1);
            m_nextAddSeq = std::max(m_nextAddSeq, s.addSeq + 1);
        }
        for (const auto& f : m_frames) {
            m_nextNameIndex = std::max(m_nextNameIndex, f.colorIndex + 1);
            m_nextAddSeq = std::max(m_nextAddSeq, f.addSeq + 1);
        }
        ++m_revision;
    }

    // Mark-in/mark-out workflow (segments only)
    void SetMarkIn(double sec) {
        m_pendingMarkIn = sec;
    }

    void SetMarkOut(double sec) {
        if (m_pendingMarkIn.has_value()) {
            AddSegment(m_pendingMarkIn.value(), sec);
            m_pendingMarkIn.reset();
        }
    }

    // Exclude-start / exclude-end workflow, same shape as mark in/out.
    void SetExcludeIn(double sec) { m_pendingExcludeIn = sec; }
    // Returns true if an exclusion was added (a start was pending).
    bool SetExcludeOut(double sec) {
        if (!m_pendingExcludeIn.has_value()) return false;
        AddExclusion(m_pendingExcludeIn.value(), sec);
        m_pendingExcludeIn.reset();
        return true;
    }
    bool HasPendingExcludeIn() const { return m_pendingExcludeIn.has_value(); }
    double GetPendingExcludeIn() const { return m_pendingExcludeIn.value_or(0.0); }

    void ClearPendingMark() { m_pendingMarkIn.reset(); }
    bool HasPendingMarkIn() const { return m_pendingMarkIn.has_value(); }
    double GetPendingMarkIn() const { return m_pendingMarkIn.value_or(0.0); }

    const std::vector<TimeRange>& GetSegments() const { return m_segments; }
    const std::vector<FrameMark>& GetFrames() const { return m_frames; }
    int GetCount() const { return static_cast<int>(m_segments.size()); }
    int GetFrameCount() const { return static_cast<int>(m_frames.size()); }
    const std::vector<ExclusionRange>& GetExclusions() const { return m_exclusions; }
    int GetExclusionCount() const { return static_cast<int>(m_exclusions.size()); }
    int GetTotalCount() const { return GetCount() + GetFrameCount() + GetExclusionCount(); }

    // Bumped on every change to the persisted marks (not the pending mark-in),
    // so callers can cheaply detect edits that need saving.
    uint64_t GetRevision() const { return m_revision; }

private:
    std::vector<TimeRange> m_segments;
    std::vector<FrameMark> m_frames;
    std::vector<ExclusionRange> m_exclusions;
    std::optional<double> m_pendingMarkIn;
    std::optional<double> m_pendingExcludeIn;
    int m_nextNameIndex = 0;
    uint64_t m_nextAddSeq = 0;
    uint64_t m_revision = 0;
};
