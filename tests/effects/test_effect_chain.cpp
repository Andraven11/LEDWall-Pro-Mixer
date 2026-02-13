// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — EffectChain + EffectFactory
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "effects/effect.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QJsonArray>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class EffectTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
    }
};

} // namespace

// ═══════════════════════════════════════════════════════════════════════════════
//  EffectFactory
// ═══════════════════════════════════════════════════════════════════════════════

TEST_F(EffectTest, FactoryCreateChromaKey) {
    auto fx = effects::EffectFactory::create(effects::EffectType::ChromaKey);
    ASSERT_NE(fx, nullptr);
    EXPECT_EQ(fx->type(), effects::EffectType::ChromaKey);
    EXPECT_FALSE(fx->name().isEmpty());
}

TEST_F(EffectTest, FactoryCreateGaussianBlur) {
    auto fx = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    ASSERT_NE(fx, nullptr);
    EXPECT_EQ(fx->type(), effects::EffectType::GaussianBlur);
}

TEST_F(EffectTest, FactoryCreateColorGrading) {
    auto fx = effects::EffectFactory::create(effects::EffectType::ColorGrading);
    ASSERT_NE(fx, nullptr);
    EXPECT_EQ(fx->type(), effects::EffectType::ColorGrading);
}

TEST_F(EffectTest, AvailableEffectsNonEmpty) {
    auto types = effects::EffectFactory::availableEffects();
    EXPECT_FALSE(types.empty());
}

TEST_F(EffectTest, DisplayNameNotEmpty) {
    auto types = effects::EffectFactory::availableEffects();
    for (auto t : types) {
        auto displayName = effects::EffectFactory::effectDisplayName(t);
        EXPECT_FALSE(displayName.isEmpty()) << "EffectType=" << static_cast<int>(t);
    }
}

TEST_F(EffectTest, CategoryNotEmpty) {
    auto types = effects::EffectFactory::availableEffects();
    for (auto t : types) {
        auto cat = effects::EffectFactory::effectCategory(t);
        EXPECT_FALSE(cat.isEmpty()) << "EffectType=" << static_cast<int>(t);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Effect — individual behavior
// ═══════════════════════════════════════════════════════════════════════════════

TEST_F(EffectTest, EnableDisable) {
    auto fx = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    ASSERT_NE(fx, nullptr);
    EXPECT_TRUE(fx->isEnabled());
    fx->setEnabled(false);
    EXPECT_FALSE(fx->isEnabled());
}

TEST_F(EffectTest, HasParameters) {
    auto fx = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    ASSERT_NE(fx, nullptr);
    EXPECT_FALSE(fx->parameters().empty());
}

TEST_F(EffectTest, SetParamByName) {
    auto fx = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    ASSERT_NE(fx, nullptr);
    if (!fx->parameters().empty()) {
        auto& first = fx->parameters().front();
        bool ok = fx->setParam(first.name, first.defaultValue);
        EXPECT_TRUE(ok);
    }
}

TEST_F(EffectTest, ResetParamsRestoresDefaults) {
    auto fx = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    ASSERT_NE(fx, nullptr);
    // Modify a parameter, then reset
    if (!fx->parameters().empty()) {
        auto& first = fx->parameters().front();
        fx->setParam(first.name, QVariant(first.maxVal));
        fx->resetParams();
        auto current = fx->getParam(first.name);
        EXPECT_EQ(current, first.defaultValue);
    }
}

TEST_F(EffectTest, JsonRoundTrip) {
    auto fx = effects::EffectFactory::create(effects::EffectType::ChromaKey);
    ASSERT_NE(fx, nullptr);
    auto json = fx->toJson();
    EXPECT_FALSE(json.isEmpty());

    // Create a second effect and load from JSON
    auto fx2 = effects::EffectFactory::create(effects::EffectType::ChromaKey);
    EXPECT_TRUE(fx2->fromJson(json));
    EXPECT_EQ(fx2->isEnabled(), fx->isEnabled());
}

TEST_F(EffectTest, UniqueIds) {
    auto a = effects::EffectFactory::create(effects::EffectType::ChromaKey);
    auto b = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    EXPECT_NE(a->id(), b->id());
}

TEST_F(EffectTest, FragmentShaderNotEmpty) {
    auto fx = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    ASSERT_NE(fx, nullptr);
    EXPECT_FALSE(fx->fragmentShaderSource().isEmpty());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  EffectChain
// ═══════════════════════════════════════════════════════════════════════════════

TEST_F(EffectTest, ChainInitiallyEmpty) {
    effects::EffectChain chain;
    EXPECT_EQ(chain.effectCount(), 0);
    EXPECT_FALSE(chain.hasEnabledEffects());
}

TEST_F(EffectTest, AddEffect) {
    effects::EffectChain chain;
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::GaussianBlur));
    EXPECT_EQ(chain.effectCount(), 1);
    EXPECT_TRUE(chain.hasEnabledEffects());
}

TEST_F(EffectTest, InsertAtIndex) {
    effects::EffectChain chain;
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::ChromaKey));
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::Sharpen));

    auto blur = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    auto* bptr = blur.get();
    chain.insertEffect(1, std::move(blur));

    EXPECT_EQ(chain.effectCount(), 3);
    EXPECT_EQ(chain.effectAt(1), bptr);
}

TEST_F(EffectTest, RemoveEffect) {
    effects::EffectChain chain;
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::ChromaKey));
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::GaussianBlur));
    EXPECT_EQ(chain.effectCount(), 2);

    auto removed = chain.removeEffect(0);
    EXPECT_NE(removed, nullptr);
    EXPECT_EQ(chain.effectCount(), 1);
}

TEST_F(EffectTest, MoveEffect) {
    effects::EffectChain chain;
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::ChromaKey));
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::GaussianBlur));
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::Sharpen));

    auto* first  = chain.effectAt(0);
    auto* second = chain.effectAt(1);
    auto* third  = chain.effectAt(2);
    chain.moveEffect(0, 2);
    // moveEffect removes at 'from', then inserts at adjustedTo = toIndex-1
    // [A,B,C] → erase A → [B,C] → insert A at 1 → [B,A,C]
    EXPECT_EQ(chain.effectAt(0), second);
    EXPECT_EQ(chain.effectAt(1), first);
    EXPECT_EQ(chain.effectAt(2), third);
    EXPECT_EQ(chain.effectCount(), 3);
}

TEST_F(EffectTest, ClearChain) {
    effects::EffectChain chain;
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::ChromaKey));
    chain.addEffect(effects::EffectFactory::create(effects::EffectType::GaussianBlur));
    chain.clear();
    EXPECT_EQ(chain.effectCount(), 0);
}

TEST_F(EffectTest, FindById) {
    effects::EffectChain chain;
    auto fx = effects::EffectFactory::create(effects::EffectType::Sharpen);
    QString id = fx->id();
    chain.addEffect(std::move(fx));

    auto* found = chain.findById(id);
    EXPECT_NE(found, nullptr);
    EXPECT_EQ(found->id(), id);

    EXPECT_EQ(chain.findById("nonexistent_id"), nullptr);
}

TEST_F(EffectTest, EnabledEffectsFilters) {
    effects::EffectChain chain;
    auto fxA = effects::EffectFactory::create(effects::EffectType::ChromaKey);
    auto fxB = effects::EffectFactory::create(effects::EffectType::GaussianBlur);
    fxB->setEnabled(false);
    chain.addEffect(std::move(fxA));
    chain.addEffect(std::move(fxB));

    auto enabled = chain.enabledEffects();
    EXPECT_EQ(static_cast<int>(enabled.size()), 1);
    EXPECT_TRUE(chain.hasEnabledEffects());
}

TEST_F(EffectTest, EffectTypeName) {
    EXPECT_STREQ(effects::effectTypeName(effects::EffectType::ChromaKey), "ChromaKey");
    EXPECT_STREQ(effects::effectTypeName(effects::EffectType::GaussianBlur), "GaussianBlur");
}
