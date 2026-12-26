// A very small VST3 effect for testing the plugin host: the input times `gain`, plus a
// quarter of it again a tenth of a second later. A gain of 0.125 makes it crash.
#include <cstring>
#include <vector>

#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/vstspeaker.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

class TestFx : public SingleComponentEffect {
  public:
    static FUnknown *create(void *) { return (IAudioProcessor *)new TestFx(); }
    tresult PLUGIN_API initialize(FUnknown *context) override {
        const tresult r = SingleComponentEffect::initialize(context);
        if (r != kResultOk) return r;
        addAudioInput(STR16("In"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Out"), SpeakerArr::kStereo);
        parameters.addParameter(STR16("Gain"), nullptr, 0, 0.5, ParameterInfo::kCanAutomate, 1);
        return kResultOk;
    }
    tresult PLUGIN_API setState(IBStream *s) override { return s->read(&gain_, 4) == kResultOk ? kResultOk : kResultFalse; }
    tresult PLUGIN_API getState(IBStream *s) override { return s->write(&gain_, 4); }
    tresult PLUGIN_API setupProcessing(ProcessSetup &setup) override {
        for (auto &line : line_) line.assign((size_t)(setup.sampleRate / 10), 0.f);
        at_ = 0;
        return SingleComponentEffect::setupProcessing(setup);
    }
    tresult PLUGIN_API process(ProcessData &d) override {
        if (gain_ == 0.125f) *(volatile int *)nullptr = 0;
        if (!d.numInputs || !d.numOutputs || line_[0].empty()) return kResultOk;
        IParamValueQueue *gain = nullptr;
        for (int i = 0; d.inputParameterChanges && i < d.inputParameterChanges->getParameterCount(); i++)
            if (d.inputParameterChanges->getParameterData(i)->getParameterId() == 1) gain = d.inputParameterChanges->getParameterData(i);
        int32 next = 0;
        for (int i = 0; i < d.numSamples; i++) {
            int32 at = 0;
            ParamValue v = 0;
            while (gain && next < gain->getPointCount() && gain->getPoint(next, at, v) == kResultOk && at <= i) gain_ = (float)v, next++;
            for (int c = 0; c < 2; c++) {
                const float in = d.inputs[0].channelBuffers32[c][i];
                d.outputs[0].channelBuffers32[c][i] = gain_ * in + 0.25f * line_[c][at_];
                line_[c][at_] = in;
            }
            at_ = (at_ + 1) % line_[0].size();
        }
        return kResultOk;
    }

  private:
    float gain_ = 0.5f;
    std::vector<float> line_[2];
    size_t at_ = 0;
};

BEGIN_FACTORY_DEF("Unofficial", "", "")
DEF_CLASS2(INLINE_UID(0x5C1F0B77, 0x8D2A4E19, 0xA04B6C3D, 0x11F2E9A4), PClassInfo::kManyInstances, kVstAudioEffectClass, "CDP Test Fx", 0,
           "Fx", "1.0.0", kVstVersionString, TestFx::create)
END_FACTORY
