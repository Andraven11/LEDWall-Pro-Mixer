#include "audio/audio_effect_chain.h"
#include "audio/eq_effect.h"
#include "audio/compressor_effect.h"
#include "audio/limiter_effect.h"
#include "audio/delay_effect.h"

#include <QJsonArray>
#include <QMutexLocker>

namespace audio {

AudioEffectChain::AudioEffectChain() = default;
AudioEffectChain::~AudioEffectChain() = default;

void AudioEffectChain::process(float* data, int frames, int channels, int sampleRate)
{
    if (!m_enabled.load(std::memory_order_relaxed))
        return;

    // Snapshot under lock (fast – just copies shared_ptr vector)
    std::vector<std::shared_ptr<AudioEffect>> snapshot;
    {
        QMutexLocker lock(&m_mutex);
        snapshot = m_effects;
    }

    for (auto& fx : snapshot) {
        if (fx && fx->isEnabled()) {
            fx->process(data, frames, channels, sampleRate);
        }
    }
}

void AudioEffectChain::addEffect(std::shared_ptr<AudioEffect> effect)
{
    QMutexLocker lock(&m_mutex);
    m_effects.push_back(std::move(effect));
}

void AudioEffectChain::removeEffect(int index)
{
    QMutexLocker lock(&m_mutex);
    if (index >= 0 && index < static_cast<int>(m_effects.size())) {
        m_effects.erase(m_effects.begin() + index);
    }
}

int AudioEffectChain::count() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_effects.size());
}

std::shared_ptr<AudioEffect> AudioEffectChain::effect(int index) const
{
    QMutexLocker lock(&m_mutex);
    if (index >= 0 && index < static_cast<int>(m_effects.size())) {
        return m_effects[index];
    }
    return nullptr;
}

std::shared_ptr<AudioEffect> AudioEffectChain::findByType(const QString& typeName) const
{
    QMutexLocker lock(&m_mutex);
    for (const auto& fx : m_effects) {
        if (fx && fx->typeName() == typeName)
            return fx;
    }
    return nullptr;
}

void AudioEffectChain::clear()
{
    QMutexLocker lock(&m_mutex);
    m_effects.clear();
}

QJsonObject AudioEffectChain::toJson() const
{
    QJsonObject obj;
    obj["enabled"] = m_enabled.load(std::memory_order_relaxed);

    QJsonArray arr;
    QMutexLocker lock(&m_mutex);
    for (const auto& fx : m_effects) {
        if (fx) {
            QJsonObject fxObj = fx->toJson();
            fxObj["type"] = fx->typeName();
            arr.append(fxObj);
        }
    }
    obj["effects"] = arr;
    return obj;
}

void AudioEffectChain::fromJson(const QJsonObject& obj)
{
    m_enabled.store(obj.value("enabled").toBool(true), std::memory_order_relaxed);

    QJsonArray arr = obj.value("effects").toArray();
    QMutexLocker lock(&m_mutex);
    m_effects.clear();

    for (const auto& val : arr) {
        QJsonObject fxObj = val.toObject();
        QString type = fxObj.value("type").toString();

        std::shared_ptr<AudioEffect> fx;
        if (type == "eq")
            fx = std::make_shared<EqEffect>();
        else if (type == "compressor")
            fx = std::make_shared<CompressorEffect>();
        else if (type == "limiter")
            fx = std::make_shared<LimiterEffect>();
        else if (type == "delay")
            fx = std::make_shared<DelayEffect>();

        if (fx) {
            fx->fromJson(fxObj);
            m_effects.push_back(std::move(fx));
        }
    }
}

std::unique_ptr<AudioEffectChain> AudioEffectChain::createDefault()
{
    auto chain = std::make_unique<AudioEffectChain>();
    chain->addEffect(std::make_shared<EqEffect>());
    chain->addEffect(std::make_shared<CompressorEffect>());
    chain->addEffect(std::make_shared<LimiterEffect>());
    chain->addEffect(std::make_shared<DelayEffect>());
    return chain;
}

} // namespace audio
