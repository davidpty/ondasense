"""Apply the OndaSense integration to PlatformIO's local ESPectre copy."""
from pathlib import Path

Import("env")
project_dir = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env.subst("$PIOENV")
library = project_dir / "ESPectre"
if "version=3.2.3" not in (library / "library.properties").read_text().splitlines():
    raise RuntimeError("Review the history integration before changing ESPectre")
src = library / "src"


def replace(path, before, after):
    path = src / path
    text = path.read_text()
    if after in text:
        return
    if text.count(before) != 1:
        raise RuntimeError(f"Unexpected ESPectre source in {path}: {before}")
    path.write_text(text.replace(before, after))


if env.subst("$PIOENV").startswith("cyd"):
    path = "core/temporal_csi_sampler.h"
    marker = "TEMPORAL_CSI_MINIMUM_COVERAGE_NUMERATOR = "
    text = (src / path).read_text()
    if marker + "1U;" not in text:
        previous = "7U;" if marker + "7U;" in text else "2U;"
        replace(path, marker + previous, marker + "1U;")

# Capture the exact model inputs before preprocessing. The two Lightweight
# inputs already have getters. No additional CSI processing is needed.
replace("core/base_detector.h", "virtual void update_state() = 0;", """virtual void update_state() = 0;
    // OndaSense: return the number of available model inputs.
    virtual unsigned history_inputs(float*) const { return 0; }""")
replace("core/lightweight_detector.h", "void update_state() override;", """void update_state() override;
  unsigned history_inputs(float* values) const override {
    values[0] = get_turb_iqr_over_mean_aggr();
    values[1] = get_turb_autocorr();
    return 2;
  }""")
replace("core/high_accuracy_detector.h", "void update_state() override;", """void update_state() override;
    float history_values[8]{};
    unsigned history_inputs(float* values) const override {
        for (unsigned i = 0; i < 8; ++i) values[i] = history_values[i];
        return 8;
    }""")
replace("core/high_accuracy_detector.cpp", "extract_features(features);", """extract_features(features);
    static_assert(ML_NUM_FEATURES == 8, "Review OndaSense history format");
    for (unsigned i = 0; i < 8; ++i) history_values[i] = features[i];""")

# This is the admitted-frame consumer in runtime.loop(), after debouncing.
# The radio callback only enqueues frames. Calibration intercepts packets
# before this point, and held scores from unready windows must be excluded.
pipeline = "runtime/esp_idf/csi_pipeline.cpp"
new_declaration = """void history_evaluation(int64_t timestamp, bool ready, bool motion, float score,
                        float threshold, int8_t rssi, bool high_accuracy,
                        const float* values, unsigned count);"""
intermediate_declaration = """void history_evaluation(int64_t timestamp, bool motion, float score, float threshold,
                        int8_t rssi, bool high_accuracy, const float* values,
                        unsigned count);"""
old_declaration = """void history_evaluation(int64_t timestamp, bool motion, float score, int8_t rssi,
                        const float* values, unsigned count);"""
pipeline_path = src / pipeline
pipeline_text = pipeline_path.read_text()
if intermediate_declaration in pipeline_text or old_declaration in pipeline_text:
    pipeline_text = pipeline_text.replace(intermediate_declaration, new_declaration)
    pipeline_text = pipeline_text.replace(old_declaration, new_declaration)
    pipeline_path.write_text(pipeline_text)
elif new_declaration not in pipeline_text:
    replace(pipeline, "namespace espectre {", """namespace espectre {
void history_evaluation(int64_t timestamp, bool ready, bool motion, float score,
                        float threshold, int8_t rssi, bool high_accuracy,
                        const float* values, unsigned count);""")
pipeline_text = pipeline_path.read_text()
while pipeline_text.count(new_declaration) > 1:
    first = pipeline_text.find(new_declaration)
    second = pipeline_text.find(new_declaration, first + len(new_declaration))
    pipeline_text = pipeline_text[:second] + pipeline_text[second + len(new_declaration):]
pipeline_path.write_text(pipeline_text)

new_hook = """detection_timing_.record(static_cast<uint32_t>(elapsed_us));
    float inputs[8];
    const unsigned available = detector_->history_inputs(inputs);
    const unsigned count = detector_->is_ready() ? available : 0;
    history_evaluation(last_detector_input_us_, detector_->is_ready(),
                       current_state == MotionState::MOTION, detector_->get_motion_metric(),
                       detector_->get_threshold(), rssi_dbm, available == 8, inputs, count);"""
intermediate_hook = """detection_timing_.record(static_cast<uint32_t>(elapsed_us));
    float inputs[8];
    const unsigned available = detector_->history_inputs(inputs);
    const unsigned count = detector_->is_ready() ? available : 0;
    history_evaluation(last_detector_input_us_, current_state == MotionState::MOTION,
                       detector_->get_motion_metric(), detector_->get_threshold(), rssi_dbm,
                       available == 8, inputs, count);"""
previous_hook = """    float inputs[8];
    const unsigned count = detector_->is_ready() ? detector_->history_inputs(inputs) : 0;
    history_evaluation(last_detector_input_us_, current_state == MotionState::MOTION,
                       detector_->get_motion_metric(), rssi_dbm, inputs, count);"""
pipeline_text = pipeline_path.read_text()
if intermediate_hook in pipeline_text:
    pipeline_text = pipeline_text.replace(intermediate_hook, new_hook)
if previous_hook in pipeline_text:
    pipeline_text = pipeline_text.replace(previous_hook, "")
if new_hook not in pipeline_text:
    anchor = "detection_timing_.record(static_cast<uint32_t>(elapsed_us));"
    if pipeline_text.count(anchor) != 1:
        raise RuntimeError(f"Unexpected ESPectre source in {pipeline_path}: detector hook")
    pipeline_text = pipeline_text.replace(anchor, new_hook)
pipeline_path.write_text(pipeline_text)
