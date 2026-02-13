#pragma once

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QColor>
#include <QMutex>

#include <memory>
#include <vector>

namespace video { class InputSource; }

namespace compositing {

class Layer;
enum class BlendMode : int;
struct LayerTransform;

/**
 * @brief A named collection of layers that compose a single "scene".
 *
 * In vMix terms, a Scene is an "Input" that can contain overlays.
 * Scenes are what Transition Engine switches between (Preview → Program).
 *
 * Layers are z-ordered bottom-to-top (index 0 = background, last = foreground).
 *
 * Thread-safety: all mutations protected by QMutex. Read operations return copies
 * or hold the lock for the duration of the call.
 */
class Scene : public QObject {
    Q_OBJECT

public:
    explicit Scene(const QString& name = QStringLiteral("Scene 1"),
                   QObject* parent = nullptr);
    ~Scene() override;

    // ── Identity ─────────────────────────────────────────────────
    [[nodiscard]] QString id() const noexcept { return m_id; }

    [[nodiscard]] QString name() const;
    void setName(const QString& name);

    // ── Layer management ─────────────────────────────────────────
    /// Add a layer for the given source at the top of the stack.
    /// Returns the new Layer pointer (owned by Scene).
    Layer* addLayer(const QString& sourceId, video::InputSource* source);

    /// Insert a layer at a specific z-index (0 = bottom).
    Layer* insertLayer(int index, const QString& sourceId, video::InputSource* source);

    /// Remove a layer by its ID. Returns true if found and removed.
    bool removeLayer(const QString& layerId);

    /// Remove all layers.
    void clearLayers();

    /// Move a layer to a new z-order position.
    bool moveLayer(const QString& layerId, int newIndex);

    /// Swap two layers by their IDs.
    bool swapLayers(const QString& layerIdA, const QString& layerIdB);

    /// Duplicate a layer (deep-copy of properties, same source).
    Layer* duplicateLayer(const QString& layerId);

    // ── Queries ──────────────────────────────────────────────────
    /// Number of layers.
    [[nodiscard]] int layerCount() const;

    /// Get layer by index (0 = bottom). Returns nullptr if out of range.
    [[nodiscard]] Layer* layerAt(int index) const;

    /// Get layer by ID. Returns nullptr if not found.
    [[nodiscard]] Layer* layerById(const QString& layerId) const;

    /// Find the index of a layer by ID. Returns -1 if not found.
    [[nodiscard]] int layerIndex(const QString& layerId) const;

    /// Get all layers ordered bottom-to-top. Thread-safe snapshot.
    [[nodiscard]] std::vector<Layer*> layers() const;

    /// Get only visible layers (respecting solo). Thread-safe snapshot.
    [[nodiscard]] std::vector<Layer*> visibleLayers() const;

    // ── Background ───────────────────────────────────────────────
    /// Scene background color (used when no layer covers a pixel).
    [[nodiscard]] QColor backgroundColor() const;
    void setBackgroundColor(const QColor& color);

    // ── Serialization ────────────────────────────────────────────
    /// Serialize scene configuration to JSON (layers, transforms, blend modes).
    [[nodiscard]] QJsonObject toJson() const;

    /// Restore layer configuration from JSON. Requires InputManager for source lookup.
    /// Returns false if deserialization fails.
    bool fromJson(const QJsonObject& json,
                  const std::function<video::InputSource*(const QString&)>& sourceLookup);

signals:
    void nameChanged(const QString& sceneId, const QString& name);
    void layerAdded(const QString& sceneId, const QString& layerId, int index);
    void layerRemoved(const QString& sceneId, const QString& layerId);
    void layerMoved(const QString& sceneId, const QString& layerId, int oldIndex, int newIndex);
    void layersChanged(const QString& sceneId);  ///< Generic "something changed"

private:
    void renumberZOrders();  ///< Recalculate z-orders after insert/remove/move

    QString                               m_id;
    QString                               m_name;
    QColor                                m_backgroundColor{Qt::black};
    std::vector<std::unique_ptr<Layer>>    m_layers;  ///< Ordered bottom (0) → top (N-1)

    mutable QMutex                        m_mutex;
};

} // namespace compositing
