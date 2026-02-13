#include "compositing/scene.h"
#include "compositing/layer.h"
#include "video/input_source.h"
#include "core/logger.h"

#include <QUuid>
#include <QJsonArray>

#include <algorithm>

namespace compositing {

// ── Construction / Destruction ───────────────────────────────────

Scene::Scene(const QString& name, QObject* parent)
    : QObject(parent)
    , m_id(QUuid::createUuid().toString(QUuid::WithoutBraces))
    , m_name(name)
{
}

Scene::~Scene() = default;

// ── Name ─────────────────────────────────────────────────────────

QString Scene::name() const {
    QMutexLocker lock(&m_mutex);
    return m_name;
}

void Scene::setName(const QString& name) {
    {
        QMutexLocker lock(&m_mutex);
        if (m_name == name) return;
        m_name = name;
    }
    emit nameChanged(m_id, name);
}

// ── Layer management ─────────────────────────────────────────────

Layer* Scene::addLayer(const QString& sourceId, video::InputSource* source) {
    QMutexLocker lock(&m_mutex);

    auto layer = std::make_unique<Layer>(sourceId, source, this);
    Layer* raw = layer.get();

    m_layers.push_back(std::move(layer));
    renumberZOrders();

    const int idx = static_cast<int>(m_layers.size()) - 1;

    lock.unlock();
    emit layerAdded(m_id, raw->id(), idx);
    emit layersChanged(m_id);

    core::Logger::info(QStringLiteral("Scene '%1': added layer '%2' (source=%3) at index %4")
        .arg(m_name, raw->id(), sourceId).arg(idx));

    return raw;
}

Layer* Scene::insertLayer(int index, const QString& sourceId, video::InputSource* source) {
    QMutexLocker lock(&m_mutex);

    const int clampedIndex = std::clamp(index, 0, static_cast<int>(m_layers.size()));

    auto layer = std::make_unique<Layer>(sourceId, source, this);
    Layer* raw = layer.get();

    m_layers.insert(m_layers.begin() + clampedIndex, std::move(layer));
    renumberZOrders();

    lock.unlock();
    emit layerAdded(m_id, raw->id(), clampedIndex);
    emit layersChanged(m_id);

    return raw;
}

bool Scene::removeLayer(const QString& layerId) {
    QMutexLocker lock(&m_mutex);

    auto it = std::find_if(m_layers.begin(), m_layers.end(),
        [&](const auto& l) { return l->id() == layerId; });

    if (it == m_layers.end()) return false;

    m_layers.erase(it);
    renumberZOrders();

    lock.unlock();
    emit layerRemoved(m_id, layerId);
    emit layersChanged(m_id);

    core::Logger::info(QStringLiteral("Scene '%1': removed layer '%2'").arg(m_name, layerId));
    return true;
}

void Scene::clearLayers() {
    QMutexLocker lock(&m_mutex);
    m_layers.clear();

    lock.unlock();
    emit layersChanged(m_id);
}

bool Scene::moveLayer(const QString& layerId, int newIndex) {
    QMutexLocker lock(&m_mutex);

    // Find current position
    int oldIndex = -1;
    for (int i = 0; i < static_cast<int>(m_layers.size()); ++i) {
        if (m_layers[i]->id() == layerId) {
            oldIndex = i;
            break;
        }
    }
    if (oldIndex < 0) return false;

    const int clampedNew = std::clamp(newIndex, 0, static_cast<int>(m_layers.size()) - 1);
    if (oldIndex == clampedNew) return true;  // already there

    // Move element: extract → reinsert
    auto layer = std::move(m_layers[oldIndex]);
    m_layers.erase(m_layers.begin() + oldIndex);
    m_layers.insert(m_layers.begin() + clampedNew, std::move(layer));
    renumberZOrders();

    lock.unlock();
    emit layerMoved(m_id, layerId, oldIndex, clampedNew);
    emit layersChanged(m_id);

    return true;
}

bool Scene::swapLayers(const QString& layerIdA, const QString& layerIdB) {
    QMutexLocker lock(&m_mutex);

    int indexA = -1, indexB = -1;
    for (int i = 0; i < static_cast<int>(m_layers.size()); ++i) {
        if (m_layers[i]->id() == layerIdA) indexA = i;
        if (m_layers[i]->id() == layerIdB) indexB = i;
    }
    if (indexA < 0 || indexB < 0 || indexA == indexB) return false;

    std::swap(m_layers[indexA], m_layers[indexB]);
    renumberZOrders();

    lock.unlock();
    emit layersChanged(m_id);
    return true;
}

Layer* Scene::duplicateLayer(const QString& layerId) {
    QMutexLocker lock(&m_mutex);

    const Layer* original = nullptr;
    int originalIdx = -1;
    for (int i = 0; i < static_cast<int>(m_layers.size()); ++i) {
        if (m_layers[i]->id() == layerId) {
            original = m_layers[i].get();
            originalIdx = i;
            break;
        }
    }
    if (!original) return nullptr;

    // Create new layer with same source
    auto dup = std::make_unique<Layer>(original->sourceId(), original->source(), this);
    dup->setName(original->name() + QStringLiteral(" (copy)"));
    dup->setOpacity(original->opacity());
    dup->setBlendMode(original->blendMode());
    dup->setVisible(original->isVisible());
    dup->setTransform(original->transform());
    dup->setTintColor(original->tintColor());

    Layer* raw = dup.get();

    // Insert right above the original
    m_layers.insert(m_layers.begin() + originalIdx + 1, std::move(dup));
    renumberZOrders();

    lock.unlock();
    emit layerAdded(m_id, raw->id(), originalIdx + 1);
    emit layersChanged(m_id);

    return raw;
}

// ── Queries ──────────────────────────────────────────────────────

int Scene::layerCount() const {
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_layers.size());
}

Layer* Scene::layerAt(int index) const {
    QMutexLocker lock(&m_mutex);
    if (index < 0 || index >= static_cast<int>(m_layers.size())) return nullptr;
    return m_layers[index].get();
}

Layer* Scene::layerById(const QString& layerId) const {
    QMutexLocker lock(&m_mutex);
    for (const auto& l : m_layers) {
        if (l->id() == layerId) return l.get();
    }
    return nullptr;
}

int Scene::layerIndex(const QString& layerId) const {
    QMutexLocker lock(&m_mutex);
    for (int i = 0; i < static_cast<int>(m_layers.size()); ++i) {
        if (m_layers[i]->id() == layerId) return i;
    }
    return -1;
}

std::vector<Layer*> Scene::layers() const {
    QMutexLocker lock(&m_mutex);
    std::vector<Layer*> result;
    result.reserve(m_layers.size());
    for (const auto& l : m_layers) result.push_back(l.get());
    return result;
}

std::vector<Layer*> Scene::visibleLayers() const {
    QMutexLocker lock(&m_mutex);

    // Check if any layer is in solo mode
    bool hasSolo = false;
    for (const auto& l : m_layers) {
        if (l->isSolo()) { hasSolo = true; break; }
    }

    std::vector<Layer*> result;
    result.reserve(m_layers.size());
    for (const auto& l : m_layers) {
        if (hasSolo) {
            // In solo mode: only show solo'd layers
            if (l->isSolo()) result.push_back(l.get());
        } else {
            // Normal mode: show visible layers
            if (l->isVisible()) result.push_back(l.get());
        }
    }
    return result;
}

// ── Background ───────────────────────────────────────────────────

QColor Scene::backgroundColor() const {
    QMutexLocker lock(&m_mutex);
    return m_backgroundColor;
}

void Scene::setBackgroundColor(const QColor& color) {
    QMutexLocker lock(&m_mutex);
    m_backgroundColor = color;
}

// ── Serialization ────────────────────────────────────────────────

QJsonObject Scene::toJson() const {
    QMutexLocker lock(&m_mutex);

    QJsonObject json;
    json[QStringLiteral("id")]   = m_id;
    json[QStringLiteral("name")] = m_name;
    json[QStringLiteral("backgroundColor")] = m_backgroundColor.name(QColor::HexArgb);

    QJsonArray layersArr;
    for (const auto& layer : m_layers) {
        QJsonObject lj;
        lj[QStringLiteral("sourceId")]  = layer->sourceId();
        lj[QStringLiteral("name")]      = layer->name();
        lj[QStringLiteral("visible")]   = layer->isVisible();
        lj[QStringLiteral("opacity")]   = static_cast<double>(layer->opacity());
        lj[QStringLiteral("blendMode")] = static_cast<int>(layer->blendMode());

        // Transform
        const auto t = layer->transform();
        QJsonObject tj;
        tj[QStringLiteral("posX")]       = static_cast<double>(t.posX);
        tj[QStringLiteral("posY")]       = static_cast<double>(t.posY);
        tj[QStringLiteral("scaleX")]     = static_cast<double>(t.scaleX);
        tj[QStringLiteral("scaleY")]     = static_cast<double>(t.scaleY);
        tj[QStringLiteral("rotation")]   = static_cast<double>(t.rotation);
        tj[QStringLiteral("anchorX")]    = static_cast<double>(t.anchorX);
        tj[QStringLiteral("anchorY")]    = static_cast<double>(t.anchorY);
        tj[QStringLiteral("cropLeft")]   = static_cast<double>(t.cropLeft);
        tj[QStringLiteral("cropRight")]  = static_cast<double>(t.cropRight);
        tj[QStringLiteral("cropTop")]    = static_cast<double>(t.cropTop);
        tj[QStringLiteral("cropBottom")] = static_cast<double>(t.cropBottom);
        lj[QStringLiteral("transform")]  = tj;

        // Tint
        lj[QStringLiteral("tintColor")] = layer->tintColor().name(QColor::HexArgb);

        layersArr.append(lj);
    }
    json[QStringLiteral("layers")] = layersArr;

    return json;
}

bool Scene::fromJson(const QJsonObject& json,
                     const std::function<video::InputSource*(const QString&)>& sourceLookup) {
    if (!json.contains(QStringLiteral("layers"))) return false;

    QMutexLocker lock(&m_mutex);

    m_layers.clear();

    if (json.contains(QStringLiteral("name")))
        m_name = json[QStringLiteral("name")].toString();

    if (json.contains(QStringLiteral("backgroundColor")))
        m_backgroundColor = QColor(json[QStringLiteral("backgroundColor")].toString());

    const auto layersArr = json[QStringLiteral("layers")].toArray();
    for (const auto& val : layersArr) {
        const auto lj = val.toObject();
        const QString sourceId = lj[QStringLiteral("sourceId")].toString();

        // Lookup source — may be nullptr if source no longer exists
        video::InputSource* source = sourceLookup ? sourceLookup(sourceId) : nullptr;

        auto layer = std::make_unique<Layer>(sourceId, source, this);

        if (lj.contains(QStringLiteral("name")))
            layer->setName(lj[QStringLiteral("name")].toString());
        if (lj.contains(QStringLiteral("visible")))
            layer->setVisible(lj[QStringLiteral("visible")].toBool(true));
        if (lj.contains(QStringLiteral("opacity")))
            layer->setOpacity(static_cast<float>(lj[QStringLiteral("opacity")].toDouble(1.0)));
        if (lj.contains(QStringLiteral("blendMode")))
            layer->setBlendMode(static_cast<BlendMode>(lj[QStringLiteral("blendMode")].toInt(0)));

        // Transform
        if (lj.contains(QStringLiteral("transform"))) {
            const auto tj = lj[QStringLiteral("transform")].toObject();
            LayerTransform t;
            t.posX       = static_cast<float>(tj[QStringLiteral("posX")].toDouble(0.0));
            t.posY       = static_cast<float>(tj[QStringLiteral("posY")].toDouble(0.0));
            t.scaleX     = static_cast<float>(tj[QStringLiteral("scaleX")].toDouble(1.0));
            t.scaleY     = static_cast<float>(tj[QStringLiteral("scaleY")].toDouble(1.0));
            t.rotation   = static_cast<float>(tj[QStringLiteral("rotation")].toDouble(0.0));
            t.anchorX    = static_cast<float>(tj[QStringLiteral("anchorX")].toDouble(0.5));
            t.anchorY    = static_cast<float>(tj[QStringLiteral("anchorY")].toDouble(0.5));
            t.cropLeft   = static_cast<float>(tj[QStringLiteral("cropLeft")].toDouble(0.0));
            t.cropRight  = static_cast<float>(tj[QStringLiteral("cropRight")].toDouble(0.0));
            t.cropTop    = static_cast<float>(tj[QStringLiteral("cropTop")].toDouble(0.0));
            t.cropBottom = static_cast<float>(tj[QStringLiteral("cropBottom")].toDouble(0.0));
            layer->setTransform(t);
        }

        // Tint
        if (lj.contains(QStringLiteral("tintColor")))
            layer->setTintColor(QColor(lj[QStringLiteral("tintColor")].toString()));

        m_layers.push_back(std::move(layer));
    }

    renumberZOrders();
    return true;
}

// ── Private ──────────────────────────────────────────────────────

void Scene::renumberZOrders() {
    for (int i = 0; i < static_cast<int>(m_layers.size()); ++i) {
        m_layers[i]->setZOrder(i);
    }
}

} // namespace compositing
