#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace dx {
    class UObject;
}

namespace game {

    enum class RumbleStrength : int {
        Off = 0,
        Low = 1,
        Medium = 2,
        High = 3,
    };

    struct RumbleSettings {
        RumbleStrength strength = RumbleStrength::Medium;
    };

    class RumbleEngine {
    public:
        RumbleEngine() = default;

        RumbleEngine(const RumbleEngine&) = delete;
        RumbleEngine& operator=(const RumbleEngine&) = delete;

        void setSettings(const RumbleSettings& settings);
        const RumbleSettings& settings() const { return settings_; }

        // Sends everything to the headset's controllers: strengths up to 1 for the left and right hand.
        // What the item in the hand does goes to the right one only. Called again while a vibration lasts.
        void setHeadsetOutput(std::function<void(float left, float right, float seconds)> output) { headsetOutput_ = std::move(output); }
        void resetPlayerTracking();
        void stopAll();

        // Observes live DeusExPlayer / Weapon / Augmentation state each frame.
        void samplePlayerState(dx::UObject* player, float dt, bool inGameplay);

        // Advances envelopes and drives the headset's controllers.
        void update(float dt, bool suppressOutput);

        // ---- Gameplay Event Triggers ----
        void playWeaponFire(std::string_view className, float recoilStrength, int hitDamage, float shotTime, bool silenced, bool handToHand);
        void playMeleeSwing();
        void playMeleeImpact(bool energyBlade, bool shockProd);
        void playDryFire();
        void playReloadStart();
        void playReloadFinish();
        void playGrenadeThrow();
        void playGrenadePlant();
        void playGepLockOn();

        void playExplosion(float distance, float radius);
        void playDamage(float amount, std::string_view damageType);
        void playDeath();
        void playHeavyStep(float strength);

        void playLanding(float impactSpeed, bool speedAugActive);
        void playWaterSplash();

        void playLockpickTick();
        void playMultitoolPulse();
        void playToolComplete();
        void playAugToggle(bool active);
        void playEnergyDepleted();
        void playKeypadKey();
        void playKeypadResult(bool granted);
        void playFrob();
        void playSkillPoints();

        // Audio-event observer called from engine::clientHearSound hook.
        void onHearSound(std::string_view soundName, float distance, float radius, bool fromPlayerOrOwned);

    private:
        enum class Curve : uint8_t {
            Linear = 0,
            ExpDecay = 1,
            RampUp = 2,
            Pulse = 3,
        };

        enum class ChannelTag : uint8_t {
            None = 0,
            WeaponFire = 1,
            Flamethrower = 2,
            Explosion = 3,
            Damage = 4,
            Heartbeat = 5,
            Lockpick = 6,
            Multitool = 7,
            Burn = 9,
        };

        struct Channel {
            bool active = false;
            Curve curve = Curve::ExpDecay;
            ChannelTag tag = ChannelTag::None;
            uint8_t priority = 1;
            int primitiveHint = 0; // 0=none, 1=tick, 2=click, 3=thud
            float delay = 0.0f;
            float elapsed = 0.0f;
            float duration = 0.0f;
            float lowStart = 0.0f;
            float lowEnd = 0.0f;
            float highStart = 0.0f;
            float highEnd = 0.0f;
            float trigL = 0.0f;
            float trigR = 0.0f;
            bool handOnly = false;
        };

        // While one exists, new vibrations belong to the hand that holds the item.
        class HandScope {
        public:
            explicit HandScope(RumbleEngine& engine) : engine_(engine), before_(engine.handOnly_) { engine.handOnly_ = true; }
            ~HandScope() { engine_.handOnly_ = before_; }
            HandScope(const HandScope&) = delete;
            HandScope& operator=(const HandScope&) = delete;

        private:
            RumbleEngine& engine_;
            bool before_;
        };

        void pushChannel(const Channel& ch, bool replaceSameTag = false);
        float strengthScale() const;
        void stopHardware();

        RumbleSettings settings_;
        std::function<void(float, float, float)> headsetOutput_;
        bool handOnly_ = false;

        static constexpr size_t kMaxChannels = 16;
        std::array<Channel, kMaxChannels> channels_ {};

        float continuousShakeLow_ = 0.0f;
        float continuousShakeHigh_ = 0.0f;
        float continuousFlameLow_ = 0.0f;
        float continuousFlameHigh_ = 0.0f;

        // Hardware throttle state
        float hwTimer_ = 0.0f;
        float lastSentLow_ = 0.0f;
        float lastSentHigh_ = 0.0f;
        float lastSentTrigL_ = 0.0f;
        float lastSentTrigR_ = 0.0f;
        bool hwActive_ = false;
        bool pendingImpulse_ = false;
        int pendingPrimHint_ = 0;
        int pendingImpulseMs_ = 0;

        // Player state tracking for diff-based detection (mod-safe)
        dx::UObject* trackedPlayer_ = nullptr;
        dx::UObject* prevWeapon_ = nullptr;
        int32_t prevClipCount_ = -1;
        bool prevWeaponFiring_ = false;
        int32_t prevLockMode_ = 0;
        bool prevHeadInWater_ = false;
        bool prevFootInWater_ = false;
        bool prevDead_ = false;
        int32_t prevHealth_ = -1;
        int32_t prevHealthHead_ = -1;
        int32_t prevHealthTorso_ = -1;
        float prevEnergy_ = -1.0f;
        float prevEnergyDrain_ = 0.0f;
        int32_t prevPoisonCounter_ = 0;
        uint32_t prevActiveAugMask_ = 0;
        bool hasPrevAugMask_ = false;
        float heartbeatTimer_ = 0.0f;
        float empPulseCooldown_ = 0.0f;
        float burnPulseCooldown_ = 0.0f;
        float soundExplosionCooldown_ = 0.0f;
        float soundToolCooldown_ = 0.0f;
        float soundFrobCooldown_ = 0.0f;
        float weaponFireCooldown_ = 0.0f;
    };

} // namespace game
