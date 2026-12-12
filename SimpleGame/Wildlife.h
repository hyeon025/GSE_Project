#pragma once
#include "WorldSimulation.h"

namespace Wildlife
{
    constexpr float DisasterBaseHealth = 12000;

    inline bool IsHostile(const Game::Animal& animal)
    {
        return animal.disasterBoss || animal.species < 3;
    }

    inline float FieldGrowthDays(double elapsed)
    {
        return (float)std::max(0.0, std::min(10.0, elapsed / Game::DayDurationSeconds - 1));
    }

    inline float MaxHealth(const LevelOne::Session& growth, int species, double elapsed = 0)
    {
        static const float base[] = {72,101,158,36,24,18};
        const float timeScale = species < 3 ? 1 + .12f * FieldGrowthDays(elapsed) : 1;
        return base[std::max(0,std::min(5,species))] * LevelOne::EnemyStrength(growth) * timeScale;
    }
    inline void InitializeStats(Game::Animal& animal, const LevelOne::Session& growth, double elapsed = 0)
    {
        if(animal.balanceInitialized || animal.disasterBoss)return;
        const float ratio=animal.maxHealth>0 ? std::max(0.f,std::min(1.f,animal.health/animal.maxHealth)) : 0.f;
        animal.maxHealth=MaxHealth(growth,animal.species,elapsed);
        animal.health=animal.maxHealth*ratio;
        animal.balanceInitialized=true;
    }
    inline float HealthRatio(const Game::Animal& animal)
    {
        return animal.maxHealth>0 ? std::max(0.f,std::min(1.f,animal.health/animal.maxHealth)) : 0.f;
    }
    inline float PlayerDamage(int species)
    {
        static const float damage[]={8,12,18};
        return damage[std::max(0,std::min(2,species))];
    }

    inline float AttackDamage(const Game::World& w, const Game::Animal& animal, bool againstResident)
    {
        if (animal.disasterBoss)
        {
            const float damage = 70 + .002f * std::max(0.f, animal.maxHealth - DisasterBaseHealth);
            return againstResident ? damage * .45f : damage;
        }
        const float characterScale = 1 + std::min(.65f, .06f * (LevelOne::EnemyStrength(w.levelOne) - 1));
        const float timeScale = 1 + .08f * FieldGrowthDays(w.time);
        return (againstResident ? 5 : PlayerDamage(animal.species)) * characterScale * timeScale;
    }

    inline bool CanFight(const Game::World& w, const Game::Animal& animal)
    {
        return animal.health > 0 &&
               (!animal.disasterBoss || (w.disaster.village >= 0 && w.disaster.expiresAt > w.time));
    }

    inline double DisasterInterval(double elapsed, int village)
    {
        const auto day = (int)std::fmod(elapsed / Game::DayDurationSeconds, 1000000.0);
        const double fraction = (Game::Hash(day, village, 703) % 1001) / 1000.0;
        return (2 + fraction) * Game::DayDurationSeconds;
    }

    inline void FinishDisaster(Game::World& w)
    {
        const double nextAt = w.time + DisasterInterval(w.time, w.disaster.village);
        w.disaster = {};
        w.disaster.nextAt = nextAt;
        w.dirty = true;
    }

    inline void SyncDisaster(Game::World& w, const Game::Animal& animal)
    {
        if (!animal.disasterBoss || w.disaster.village < 0 || w.disaster.expiresAt <= 0) return;
        if (animal.health <= 0 || w.disaster.expiresAt <= w.time)
        {
            FinishDisaster(w);
            return;
        }
        auto& state = w.disaster;
        if (state.health == animal.health && state.position.x == animal.actor.p.x &&
            state.position.y == animal.actor.p.y) return;
        state.health = animal.health;
        state.position = animal.actor.p;
        w.dirty = true;
    }

    inline void RemoveInactiveDisaster(Game::World& w)
    {
        w.wildlife.erase(std::remove_if(w.wildlife.begin(), w.wildlife.end(), [&](const Game::Animal& animal)
        {
            return animal.disasterBoss && !CanFight(w, animal);
        }), w.wildlife.end());
    }

    inline float DisasterMaxHealth(const Game::World& w, int village)
    {
        float advancement = 0;
        int population = 0;
        for (const auto& npc : w.npcs)
        {
            if (npc.life.village != village || !npc.life.alive) continue;
            advancement += std::max(0, std::min(80, npc.power - 20)) / 80.f;
            ++population;
        }
        const float residentScale = population > 0 ? advancement / population : 0;
        const float elapsedScale = (float)std::max(0.0, std::min(1.0, w.time / (30 * Game::DayDurationSeconds)));
        return DisasterBaseHealth + 8000 * elapsedScale + 6000 * residentScale;
    }

    inline bool SpawnDisaster(Game::World& w)
    {
        const int day = (int)std::fmod(w.time / Game::DayDurationSeconds, 1000000.0);
        const int firstVillage = Game::Hash(day, 0, 709) % Society::VillageCount;
        for (int offset = 0; offset < Society::VillageCount; ++offset)
        {
            const int village = (firstVillage + offset) % Society::VillageCount;
            const auto center = Game::VillageCenter(village);
            for (int attempt = 0; attempt < 32; ++attempt)
            {
                const unsigned hash = Game::Hash(day, village, 719 + attempt);
                const double angle = (hash % 65536) * 6.283185307179586 / 65536;
                const double radius = 300 + (hash / 65536) % 101;
                const Game::Vec p(center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius);
                if (Game::Distance(w.player.p, p) < 550 || !Game::Walkable(p)) continue;
                if (std::any_of(w.npcs.begin(), w.npcs.end(), [&](const Game::Npc& npc)
                {
                    return npc.life.alive && Game::Distance(p, npc.p) < 75;
                })) continue;
                if (std::any_of(w.wildlife.begin(), w.wildlife.end(), [&](const Game::Animal& animal)
                {
                    return animal.health > 0 && Game::Distance(p, animal.actor.p) < 72;
                })) continue;

                auto& state = w.disaster;
                state.nextAt = 0;
                state.expiresAt = w.time + .5 * Game::DayDurationSeconds;
                state.village = village;
                state.position = p;
                state.health = state.maxHealth = DisasterMaxHealth(w, village);
                w.dirty = true;
                return true;
            }
        }
        return false;
    }

    inline void UpdateDisaster(Game::World& w)
    {
        auto& state = w.disaster;
        const auto boss = std::find_if(w.wildlife.begin(), w.wildlife.end(), [](const Game::Animal& animal)
        {
            return animal.disasterBoss;
        });
        if (state.village >= 0 && state.expiresAt > 0)
        {
            if (state.expiresAt <= w.time || state.health <= 0 || (boss != w.wildlife.end() && boss->health <= 0))
                FinishDisaster(w);
            else if (boss != w.wildlife.end())
                return;
        }
        if (boss != w.wildlife.end()) RemoveInactiveDisaster(w);
        if (state.expiresAt <= 0 || state.village < 0)
        {
            if (state.nextAt <= 0)
            {
                state.nextAt = w.time + 2.25 * Game::DayDurationSeconds;
                w.dirty = true;
            }
            if (w.time < state.nextAt) return;
            if (!SpawnDisaster(w))
            {
                state.nextAt = w.time + .1 * Game::DayDurationSeconds;
                w.dirty = true;
                return;
            }
        }

        Game::Animal animal;
        animal.disasterBoss = true;
        animal.species = 2;
        animal.health = state.health;
        animal.maxHealth = state.maxHealth;
        animal.balanceInitialized = true;
        animal.actor.id = Society::VillageCount * 9 + 1;
        animal.actor.p = animal.actor.home = animal.destination = state.position;
        animal.actor.life.activity = Society::Wandering;
        animal.wander = 1;
        w.wildlife.push_back(animal);
    }

    inline void RewardPlayerKill(Game::World& w, const Game::Animal& animal)
    {
        if (w.player.bread < 1000)
        {
            GameAudio::Emit(GameAudio::Cue::Pickup, w.player.p.x, w.player.p.y);
        }
        w.player.bread = std::min(1000, w.player.bread + (animal.disasterBoss ? 12 : 1));
        w.player.echo[0] += animal.disasterBoss ? 8 : 1;
    }

    inline const char* Asset(int species)
    {
        static const char* names[]={"MOB_Wolf","MOB_Boar","MOB_Bear","MOB_Stag","MOB_Goat","MOB_Hare"};
        return names[species%6];
    }
    // Exported head/muzzle points toward glTF +Z, converted to game -Y.
    inline float Yaw(Game::Vec direction)
    {
        return (float)(std::atan2(direction.y,direction.x)+1.5707963267948966);
    }
    inline void Initialize(Game::World& w)
    {
        if(w.wildlifeInitialized)return;
        for(int group=0;group<2;++group)for(int v=0;v<Society::VillageCount;++v)
        for(int species=0;species<(group==0 ? 6 : 3);++species)
        {
            Game::Animal animal;animal.species=species;
            animal.actor.id=(group==0 ? v*6 : Society::VillageCount*6+v*3)+species+1;
            InitializeStats(animal,w.levelOne,w.time);
            auto center=Game::VillageCenter(v);
            for(int attempt=0;attempt<64;++attempt)
            {
                unsigned h=Game::Hash(v,species,831+group*64+attempt);
                double angle=(h%65536)*6.283185307179586/65536;
                double radius=species<3 ? 680+(h/31)%130 : 250+(h/31)%380;
                Game::Vec p(center.x+std::cos(angle)*radius,center.y+std::sin(angle)*radius);
                if(!Game::Walkable(p))continue;
                if(species<3 && std::any_of(w.wildlife.begin(),w.wildlife.end(),[&](const Game::Animal& other)
                {
                    return Game::Distance(p,other.actor.home)<(other.species<3 ? 90 : 32);
                }))continue;
                animal.actor.p=animal.actor.home=p;
                animal.destination=p;
                animal.actor.life.activity=Society::Wandering;
                animal.wander=animal.actor.id%7;
                w.wildlife.push_back(animal);
                break;
            }
        }
        w.wildlifeInitialized=true;
    }
    inline void AbandonBlockedChase(Game::Animal& a,unsigned sequence)
    {
        a.actor.life.target=0;
        a.chasing=false;
        a.blockedChaseTime=0;
        a.chaseRetry=2.5;
        a.actor.life.navigation.valid=false;
        a.wander=5+a.actor.id%6;

        // Prefer a local escape that can be walked even when the search budget is spent.
        for(unsigned attempt=0;attempt<8;++attempt)
        {
            const auto goal=Society::NearbyPoint(a.actor,a.actor.p,80,sequence+attempt);
            if(Game::Distance(a.actor.p,goal)>=12 && Game::Distance(a.actor.home,goal)<380 &&
               NpcNavigation::Clear(a.actor.p,goal))
            {
                a.destination=goal;
                return;
            }
        }
        a.destination=Society::NearbyPoint(a.actor,a.actor.home,120,sequence);
    }
    inline void Update(Game::World& w,double dt,bool playerPresent)
    {
        Initialize(w);
        UpdateDisaster(w);
        w.wildlifePlayerCooldown=std::max(0.0,w.wildlifePlayerCooldown-dt);
        for(auto& a:w.wildlife)
        {
            InitializeStats(a,w.levelOne,w.time);
            a.cooldown=std::max(0.0,a.cooldown-dt);
            a.chaseRetry=std::max(0.0,a.chaseRetry-dt);
            a.hitFlash=std::max(0.f,a.hitFlash-(float)dt);
            if(a.health<=0)
            {
                a.respawn=std::max(0.0,a.respawn-dt);
                if(a.respawn<=0 && Game::Distance(w.player.p,a.actor.home)>220)
                {
                    a.health=a.maxHealth;a.balanceInitialized=false;
                    InitializeStats(a,w.levelOne,w.time); // A new encounter snapshots current growth.
                    a.hitFlash=0;a.cooldown=0;
                    a.actor.p=a.actor.home;a.chasing=false;a.actor.life.target=0;
                    a.moving=false;a.actor.motion.Stop();
                    a.blockedChaseTime=0;a.chaseRetry=0;a.wander=0;
                    a.actor.life.navigation.valid=false;
                }
                continue;
            }
            double distance=Game::Distance(a.actor.p,w.player.p);
            auto before=a.actor.p;
            const bool danger=IsHostile(a);
            const double detection = a.disasterBoss ? 350 : Game::WeatherAt(w.time) == Game::Weather::Fog ? 100 : 155;
            const double pursuit=a.disasterBoss ? 530 : 300;
            const int previousTarget=a.actor.life.target;
            a.actor.life.target=0;
            const bool withinLeash=a.disasterBoss
                ? Game::Distance(a.actor.p,Game::VillageCenter(w.disaster.village))<730
                : Game::Distance(a.actor.p,a.actor.home)<380;
            if(previousTarget!=0 && !withinLeash)
            {
                a.chaseRetry=2.5;
            }
            if(danger && a.chaseRetry<=0 && withinLeash)
            {
                auto* resident=Society::Find(w,previousTarget);
                if(resident && resident->life.alive &&
                   (resident->id!=w.story.childId || w.story.childComplete) &&
                   Game::Distance(a.actor.p,resident->p)<pursuit && !Game::ResidentIndoors(w, *resident))
                {
                    a.actor.life.target=resident->id;
                }
                else if(playerPresent && distance<(a.chasing && previousTarget<=0 ? pursuit : detection))
                {
                    a.actor.life.target=-1;
                }
                else
                {
                    double nearestSquared=detection*detection;
                    for(const auto& npc:w.npcs)
                    {
                        if(!npc.life.alive || (npc.id==w.story.childId && !w.story.childComplete))continue;
                        const double dx=npc.p.x-a.actor.p.x, dy=npc.p.y-a.actor.p.y;
                        const double distanceSquared=dx*dx+dy*dy;
                        if(distanceSquared>=nearestSquared)continue;
                        if(Game::ResidentIndoors(w, npc))continue;
                        nearestSquared=distanceSquared;
                        a.actor.life.target=npc.id;
                    }
                }
            }
            a.chasing=a.actor.life.target!=0;
            if(!a.chasing)
            {
                a.blockedChaseTime=0;
                if(previousTarget!=0)
                {
                    a.wander=0;
                    a.actor.life.navigation.valid=false;
                }
            }
            if(!a.disasterBoss && !a.chasing && distance>1300)
            {
                a.moving=false;
                a.actor.motion.Update(0,0,0,0);
                continue;
            }
            bool inAttackRange=false;
            if(a.chasing)
            {
                auto* resident=Society::Find(w,a.actor.life.target);
                const auto target=resident ? resident->p : w.player.p;
                const double targetDistance=Game::Distance(a.actor.p,target);
                inAttackRange=targetDistance<=(a.disasterBoss ? 43 : 27) &&
                    Game::VillageHallAt(a.actor.p)==Game::VillageHallAt(target) && NpcNavigation::Clear(a.actor.p,target);
                if(previousTarget!=a.actor.life.target)
                {
                    a.pursuitGoal=target;
                    a.chaseProgressAnchor=before;
                    a.actor.life.navigation.valid=false;
                }
                if(!inAttackRange)
                {
                    // Refresh a nearby cached goal, but only stop chasing within a narrow movement tolerance.
                    if(Game::Distance(a.pursuitGoal,target)>=24 || Game::Distance(a.actor.p,a.pursuitGoal)<12)
                        a.pursuitGoal=target;
                    static const double chaseSpeeds[]={74,65,58};
                    const double chaseSpeed=a.disasterBoss ? 112 : chaseSpeeds[a.species];
                    Society::Move(a.actor,a.pursuitGoal,dt,&w.society.navigationBudget,chaseSpeed,false,1);
                }
                else if(a.cooldown<=0 && (resident || w.wildlifePlayerCooldown<=0))
                {
                    if(targetDistance>.001)a.yaw=Yaw({target.x-a.actor.p.x,target.y-a.actor.p.y});
                    a.cooldown=a.disasterBoss ? 1.2 : 1.8;
                    if(resident)
                    {
                        resident->life.health=std::max(0.f,resident->life.health-AttackDamage(w,a,true));
                        GameAudio::Emit(GameAudio::Cue::ResidentHurt, resident->p.x, resident->p.y);
                        resident->life.hitFlash=Society::HitFlashDuration;
                        w.dirty=true;
                        if(resident->life.health<=0)
                            Society::Die(w,*resident,Society::WildlifeKiller);
                        else
                            Society::BeginWildlifeReaction(*resident,a.actor.p);
                    }
                    else
                    {
                        const float damage = AttackDamage(w,a,false) * Game::EquipmentDamageTakenMultiplier(w.player);
                        w.player.health = std::max(0.f, w.player.health - damage);
                        GameAudio::Emit(GameAudio::Cue::PlayerHurt, w.player.p.x, w.player.p.y);
                        w.wildlifePlayerCooldown=1;
                        if(w.player.health<=0)Game::Die(w,Story::VillageRaid);
                    }
                }
            }
            else
            {
                a.wander-=dt;
                if(a.wander<=0)
                {
                    a.destination=Society::NearbyPoint(a.actor,a.actor.home,120,(unsigned)(w.time/3)+a.actor.id);
                    a.wander=5+a.actor.id%6;
                }
                if(!danger && playerPresent && distance<95)
                {
                    Game::Vec away(a.actor.p.x-w.player.p.x,a.actor.p.y-w.player.p.y);
                    double length=std::max(1.0,std::hypot(away.x,away.y));
                    Game::Vec flee(a.actor.p.x+away.x/length*80,a.actor.p.y+away.y/length*80);
                    if(Game::Walkable(flee))a.destination=flee;
                }
                Society::Move(a.actor,a.destination,dt,&w.society.navigationBudget,0,false);
            }
            Game::Vec travel(a.actor.p.x-before.x,a.actor.p.y-before.y);
            a.moving=std::hypot(travel.x,travel.y)>.001;
            if(a.moving)a.yaw=Yaw(travel);
            if(a.chasing)
            {
                // Small reversals near a corner are not enough progress to keep a pursuit alive.
                if(inAttackRange || Game::Distance(a.actor.p,a.chaseProgressAnchor)>=6)
                {
                    a.chaseProgressAnchor=a.actor.p;
                    a.blockedChaseTime=0;
                }
                else
                {
                    a.blockedChaseTime+=dt;
                    if(a.blockedChaseTime>=1.0)
                        AbandonBlockedChase(a,(unsigned)(w.time/3)+a.actor.id+1);
                }
            }
            a.actor.motion.Update(travel.x,travel.y,travel.x,travel.y,a.chasing);
            SyncDisaster(w,a);
        }
    }
    inline bool Attack(Game::World& w)
    {
        if(w.wildlifePlayerCooldown>0)return false;
        Game::Animal* nearest=nullptr;double best=65;
        for(auto& a:w.wildlife)
        {
            InitializeStats(a,w.levelOne,w.time);
            double d=Game::Distance(a.actor.p,w.player.p);
            if(CanFight(w,a) && d<best && NpcNavigation::Clear(w.player.p,a.actor.p)) {best=d;nearest=&a;}
        }
        if(!nearest)return false;
        const float damage = LevelOne::BaseDamage(w.levelOne) * Game::EquipmentDamageMultiplier(w.player);
        nearest->health = std::max(0.f, nearest->health - damage);
        nearest->chasing = IsHostile(*nearest);
        GameAudio::Emit(GameAudio::Cue::Attack, w.player.p.x, w.player.p.y);
        GameAudio::Emit(GameAudio::Cue::MonsterHit, nearest->actor.p.x, nearest->actor.p.y);
        nearest->hitFlash=Society::HitFlashDuration;
        w.wildlifePlayerCooldown=.5;
        if(nearest->health<=0)
        {
            if(!nearest->disasterBoss)nearest->respawn=45;
            RewardPlayerKill(w,*nearest);
        }
        if(nearest->disasterBoss)
        {
            SyncDisaster(w,*nearest);
            RemoveInactiveDisaster(w);
        }
        w.dirty=true;return true;
    }
}
