#pragma once

// Pure FPS logic with no game dependencies, so it can be unit tested.
class FpsMonitor {
public:
    struct Sample {
        bool ready = false;        // a new one second sample is available
        bool triggerBoost = false; // true only once per level
        double fps = 0.0;
    };

    void configure(bool autoBoost, int threshold) {
        m_autoBoost = autoBoost;
        m_threshold = threshold;
    }

    Sample addFrame(double seconds) {
        Sample sample;
        if (seconds <= 0.0) return sample;

        // A long gap means pause or app switch, not low FPS.
        if (seconds > 0.5) {
            m_window = 0.0;
            m_frames = 0;
            m_lowSeconds = 0;
            return sample;
        }

        m_window += seconds;
        m_frames++;
        m_totalTime += seconds;
        m_totalFrames++;
        if (m_window < 1.0) return sample;

        sample.ready = true;
        sample.fps = m_frames / m_window;
        m_window = 0.0;
        m_frames = 0;

        if (m_autoBoost && !m_boosted) {
            m_lowSeconds = sample.fps < m_threshold ? m_lowSeconds + 1 : 0;
            if (m_lowSeconds >= 3) {
                m_boosted = true;
                sample.triggerBoost = true;
            }
        }
        return sample;
    }

    bool boosted() const { return m_boosted; }
    double averageFps() const { return m_totalTime > 0.0 ? m_totalFrames / m_totalTime : 0.0; }

private:
    double m_window = 0.0;
    double m_totalTime = 0.0;
    int m_frames = 0;
    int m_totalFrames = 0;
    int m_lowSeconds = 0;
    int m_threshold = 50;
    bool m_autoBoost = false;
    bool m_boosted = false;
};
