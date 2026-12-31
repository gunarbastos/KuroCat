#pragma once

#include <gst/app/gstappsrc.h>
#include <gst/gst.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../shared/PurrSynth.hpp"

class PurrAudio {
public:
    PurrAudio() = default;
    PurrAudio(const PurrAudio&) = delete;
    PurrAudio& operator=(const PurrAudio&) = delete;
    ~PurrAudio() { stopImmediately(); }

    void update(float requestedLevel, bool enabled, float dt, bool pauses) {
        if (pauses != pauses_) {
            stop();
            loop_.clear();
            pauses_ = pauses;
        }
        dt = std::clamp(dt, 0.0f, 0.25f);
        retryAfterSeconds_ = std::max(0.0f, retryAfterSeconds_ - dt);
        const float target = enabled ? std::clamp(requestedLevel, 0.0f, 1.0f) : 0.0f;
        const float response = target > level_ ? 8.0f : 3.6f;
        level_ += (target - level_) * (1.0f - std::exp(-response * dt));

        if (!pipeline_ && target > 0.015f && retryAfterSeconds_ <= 0.0f) start();
        if (!pipeline_) return;

        pollBus();
        if (!pipeline_) return;

        // Keep the purr gentle.  The user's normal per-application mixer remains the final volume.
        g_object_set(volume_, "volume", (double)(level_ * 0.24f), nullptr);
        if (target > 0.001f || level_ > 0.004f) {
            silentSeconds_ = 0.0f;
        } else {
            silentSeconds_ += dt;
            if (silentSeconds_ >= 3.0f) stopImmediately();
        }
    }

    void stop() { stopImmediately(); level_ = 0.0f; }

    bool isStreaming() const { return pipeline_ != nullptr; }

private:
    GstElement* pipeline_ = nullptr;
    GstElement* source_ = nullptr;
    GstElement* volume_ = nullptr;
    GstElement* sink_ = nullptr;
    std::vector<float> loop_;
    bool pauses_ = false;
    std::atomic<size_t> cursor_{0};
    std::atomic<guint64> framesPushed_{0};
    float level_ = 0.0f;
    float silentSeconds_ = 0.0f;
    float retryAfterSeconds_ = 0.0f;
    bool gstInitialized_ = false;
    bool gstInitializationAttempted_ = false;

    static void onNeedData(GstElement*, guint suggestedBytes, gpointer userData) {
        static_cast<PurrAudio*>(userData)->pushSamples(suggestedBytes);
    }

    bool initializeGStreamer() {
        if (gstInitializationAttempted_) return gstInitialized_;
        gstInitializationAttempted_ = true;
        GError* error = nullptr;
        gstInitialized_ = gst_init_check(nullptr, nullptr, &error) == TRUE;
        if (!gstInitialized_) {
            std::fprintf(stderr, "[KuroCat purr] GStreamer initialization failed: %s\n",
                         error && error->message ? error->message : "unknown error");
        }
        if (error) g_error_free(error);
        return gstInitialized_;
    }

    void start() {
        if (!initializeGStreamer()) return;
        if (loop_.empty()) loop_ = KuroCatPurr::makeLoop(pauses_);

        source_ = gst_element_factory_make("appsrc", "purr-source");
        GstElement* convert = gst_element_factory_make("audioconvert", "purr-convert");
        GstElement* resample = gst_element_factory_make("audioresample", "purr-resample");
        volume_ = gst_element_factory_make("volume", "purr-volume");

        GstElementFactory* pipewireFactory = gst_element_factory_find("pipewiresink");
        const char* sinkFactory = pipewireFactory ? "pipewiresink" : "autoaudiosink";
        if (pipewireFactory) gst_object_unref(pipewireFactory);
        sink_ = gst_element_factory_make(sinkFactory, "purr-output");
        pipeline_ = gst_pipeline_new("kurocat-purr");
        if (!pipeline_ || !source_ || !convert || !resample || !volume_ || !sink_) {
            std::fprintf(stderr, "[KuroCat purr] Required GStreamer audio elements are unavailable\n");
            if (source_) gst_object_unref(source_);
            if (convert) gst_object_unref(convert);
            if (resample) gst_object_unref(resample);
            if (volume_) gst_object_unref(volume_);
            if (sink_) gst_object_unref(sink_);
            if (pipeline_) gst_object_unref(pipeline_);
            pipeline_ = source_ = volume_ = sink_ = nullptr;
            retryAfterSeconds_ = 10.0f;
            return;
        }

        GstCaps* caps = gst_caps_new_simple("audio/x-raw",
            "format", G_TYPE_STRING, "F32LE",
            "layout", G_TYPE_STRING, "interleaved",
            "rate", G_TYPE_INT, KuroCatPurr::SampleRate,
            "channels", G_TYPE_INT, 1,
            nullptr);
        g_object_set(source_, "caps", caps, "format", GST_FORMAT_TIME,
                     "is-live", TRUE, "block", TRUE, nullptr);
        gst_caps_unref(caps);
        g_signal_connect(source_, "need-data", G_CALLBACK(onNeedData), this);
        g_object_set(volume_, "volume", 0.0, nullptr);

        if (g_object_class_find_property(G_OBJECT_GET_CLASS(sink_), "client-name")) {
            g_object_set(sink_, "client-name", "KuroCat Purr", nullptr);
        }
        if (g_object_class_find_property(G_OBJECT_GET_CLASS(sink_), "stream-properties")) {
            GstStructure* props = gst_structure_new("properties",
                "application.name", G_TYPE_STRING, "KuroCat",
                "media.name", G_TYPE_STRING, "KuroCat Purr",
                "media.role", G_TYPE_STRING, "game",
                "node.description", G_TYPE_STRING, "KuroCat Purr",
                nullptr);
            g_object_set(sink_, "stream-properties", props, nullptr);
            gst_structure_free(props);
        }

        gst_bin_add_many(GST_BIN(pipeline_), source_, convert, resample, volume_, sink_, nullptr);
        if (!gst_element_link_many(source_, convert, resample, volume_, sink_, nullptr)) {
            std::fprintf(stderr, "[KuroCat purr] Could not link GStreamer audio pipeline\n");
            stopImmediately();
            retryAfterSeconds_ = 10.0f;
            return;
        }

        cursor_.store(0);
        framesPushed_.store(0);
        silentSeconds_ = 0.0f;
        if (gst_element_set_state(pipeline_, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
            std::fprintf(stderr, "[KuroCat purr] Audio output failed to start\n");
            stopImmediately();
            retryAfterSeconds_ = 10.0f;
        }
    }

    void pushSamples(guint suggestedBytes) {
        if (!pipeline_ || loop_.empty()) return;
        guint frames = suggestedBytes > 0 ? suggestedBytes / sizeof(float) : 2048;
        frames = std::clamp(frames, 256u, 8192u);
        GstBuffer* buffer = gst_buffer_new_allocate(nullptr, (gsize)frames * sizeof(float), nullptr);
        if (!buffer) return;

        GstMapInfo map{};
        if (!gst_buffer_map(buffer, &map, GST_MAP_WRITE)) {
            gst_buffer_unref(buffer);
            return;
        }
        float* output = reinterpret_cast<float*>(map.data);
        size_t cursor = cursor_.load();
        for (guint frame = 0; frame < frames; ++frame) {
            output[frame] = loop_[cursor];
            cursor = (cursor + 1) % loop_.size();
        }
        cursor_.store(cursor);
        gst_buffer_unmap(buffer, &map);

        const guint64 firstFrame = framesPushed_.fetch_add(frames);
        GST_BUFFER_PTS(buffer) = gst_util_uint64_scale(firstFrame, GST_SECOND, KuroCatPurr::SampleRate);
        GST_BUFFER_DURATION(buffer) = gst_util_uint64_scale(frames, GST_SECOND, KuroCatPurr::SampleRate);
        if (gst_app_src_push_buffer(GST_APP_SRC(source_), buffer) != GST_FLOW_OK) {
            // The main loop will observe any bus error and retry on the next petting session.
        }
    }

    void pollBus() {
        GstBus* bus = gst_element_get_bus(pipeline_);
        if (!bus) return;
        GstMessage* message = gst_bus_pop_filtered(bus,
            (GstMessageType)(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));
        gst_object_unref(bus);
        if (!message) return;

        if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR) {
            GError* error = nullptr;
            gchar* details = nullptr;
            gst_message_parse_error(message, &error, &details);
            std::fprintf(stderr, "[KuroCat purr] Audio stream stopped: %s\n",
                         error && error->message ? error->message : "unknown error");
            if (error) g_error_free(error);
            g_free(details);
        }
        gst_message_unref(message);
        stopImmediately();
        retryAfterSeconds_ = 10.0f;
    }

    void stopImmediately() {
        if (pipeline_) {
            gst_element_set_state(pipeline_, GST_STATE_NULL);
            gst_object_unref(pipeline_);
        }
        pipeline_ = source_ = volume_ = sink_ = nullptr;
        cursor_.store(0);
        framesPushed_.store(0);
        silentSeconds_ = 0.0f;
    }
};
