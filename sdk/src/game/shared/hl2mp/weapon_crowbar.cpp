//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose:		Crowbar - an old favorite
//
//				Levye mod: right click throws the crowbar. It spins through
//				the air, hurts what it hits and sticks into walls. Right click
//				(or reload) pulls it back along a curve, hitting anything on
//				the way, until it lands back in the hand.
//
//				While it is stuck, left click pulls the player to it, like
//				the grappling hook in Sekiro. On a wall or ceiling the player
//				hangs from it; jump kicks off (taking the crowbar along),
//				duck or right click lets go.
//
//				Middle click while it is stuck opens a portal on that surface
//				and calls it back: blue, then orange (levye_portal.cpp).
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"
#include "hl2mp/weapon_crowbar.h"
#include "hl2mp/levye_portal.h"
#include "weapon_hl2mpbasehlmpcombatweapon.h"
#include "gamerules.h"
#include "ammodef.h"
#include "mathlib/mathlib.h"
#include "in_buttons.h"
#include "vstdlib/random.h"
#include "npcevent.h"

#if defined( CLIENT_DLL )
	#include "c_hl2mp_player.h"
	#include "prediction.h"
#else
	#include "hl2mp_player.h"
	#include "ai_basenpc.h"
	#include "IEffects.h"
	#include "Sprite.h"
	#include "SpriteTrail.h"
	#include "shake.h"
	#include "ipredictionsystem.h"
#endif


// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define	CROWBAR_RANGE	75.0f
#define	CROWBAR_REFIRE	0.4f

#define LEVYE_RELEASE_DELAY	0.1f	// from the start of the throw swing to letting go
									// (not a whole number of ticks, so client and server
									// cannot round the release onto different ticks)
#define LEVYE_MODEL			"models/weapons/w_crowbar.mdl"
#define LEVYE_HANG_DROP		70.0f	// player origin below the crowbar while hanging (eyes level with it)
#define LEVYE_HANG_OFFSET	24.0f	// and this far out from the surface
#define LEVYE_HANG_SIDE		12.0f	// and this far to its left

// The pull moves the player, which the client predicts, so these are replicated.
ConVar levye_pull_speed( "levye_pull_speed", "1300", FCVAR_REPLICATED, "Speed of the pull to the stuck crowbar (units/s)" );
ConVar levye_jump_off( "levye_jump_off", "400", FCVAR_REPLICATED, "Upward speed when jumping off while hanging" );

// Frame time probe: set it on the server (replicated) and frames longer than this
// many ms are printed to the console together with the throw/catch moments.
ConVar levye_hitch_ms( "levye_hitch_ms", "0", FCVAR_REPLICATED, "Print frames longer than this many ms, and crowbar events, to the console (0: off)" );

static void LevyeMark( const char *pszEvent )
{
	if ( levye_hitch_ms.GetFloat() > 0.0f )
	{
		Msg( "[levye] %s %s t=%.3f\n",
#ifdef CLIENT_DLL
			"cl",
#else
			"sv",
#endif
			pszEvent, Plat_FloatTime() );
	}
}

#ifdef CLIENT_DLL
class CLevyeHitchProbe : public CAutoGameSystemPerFrame
{
public:
	CLevyeHitchProbe() : CAutoGameSystemPerFrame( "CLevyeHitchProbe" ) {}

	virtual void Update( float frametime )
	{
		float flLimit = levye_hitch_ms.GetFloat();
		if ( flLimit <= 0.0f )
			return;

		float flMs = gpGlobals->absoluteframetime * 1000.0f;
		if ( flMs > flLimit )
		{
			Msg( "[levye] frame %.1f ms t=%.3f\n", flMs, Plat_FloatTime() );
		}
	}
};
static CLevyeHitchProbe s_LevyeHitchProbe;
#endif


#ifndef CLIENT_DLL

//-----------------------------------------------------------------------------
// Tuning. Server side, change them live from the console.
//-----------------------------------------------------------------------------
ConVar levye_throw_speed( "levye_throw_speed", "1800", FCVAR_NONE, "Speed of the thrown crowbar (units/s)" );
ConVar levye_throw_gravity( "levye_throw_gravity", "0.2", FCVAR_NONE, "Gravity multiplier for the flying crowbar" );
ConVar levye_throw_damage( "levye_throw_damage", "75", FCVAR_NONE, "Damage of the thrown crowbar" );
ConVar levye_throw_force( "levye_throw_force", "1.5", FCVAR_NONE, "Push force multiplier on a hit" );
ConVar levye_return_damage( "levye_return_damage", "40", FCVAR_NONE, "Damage to anything in the way while it flies back" );
ConVar levye_return_speed( "levye_return_speed", "1800", FCVAR_NONE, "Return speed (units/s, sets how long it takes)" );
ConVar levye_return_curve( "levye_return_curve", "0.3", FCVAR_NONE, "Sideways bend of the return arc (fraction of the distance)" );
ConVar levye_spin( "levye_spin", "1440", FCVAR_NONE, "Spin speed (degrees/s)" );
ConVar levye_roll_offset( "levye_roll_offset", "0", FCVAR_NONE, "Roll correction for the model's long axis" );
ConVar levye_stick_pitch( "levye_stick_pitch", "180", FCVAR_NONE, "Pitch added when it sticks (180: hook end in the wall, straight end out)" );
ConVar levye_stick_depth( "levye_stick_depth", "-8", FCVAR_NONE, "Shift along the flight direction when it sticks (units; -8 buries ~8 units of the hook)" );
ConVar levye_rest_pitch( "levye_rest_pitch", "0", FCVAR_NONE, "Pitch it lies at after falling to the floor" );
ConVar levye_fx( "levye_fx", "1", FCVAR_NONE, "Crowbar effects: trail, glow, light flashes (0: off)" );

#define LEVYE_TRAIL_SPRITE	"sprites/laserbeam.vmt"
#define LEVYE_GLOW_SPRITE	"sprites/light_glow02_add.vmt"

// Outgoing is hot orange, returning is icy blue: you can tell at a glance which way it goes.
static const color32 s_LevyeThrowColor	= { 255, 140, 40, 255 };
static const color32 s_LevyeReturnColor	= { 90, 190, 255, 255 };

// A short flash of light from a temp entity. Works from inside player
// commands too, where the host would otherwise be filtered out.
static void LevyeFlash( const Vector &vecPos, const color32 &color, float flRadius, float flTime )
{
	if ( !levye_fx.GetBool() )
		return;

	CDisablePredictionFiltering disabler;
	CPVSFilter filter( vecPos );
	te->DynamicLight( filter, 0.0f, &vecPos, color.r, color.g, color.b, 2, flRadius, flTime, flRadius / flTime );
}


//-----------------------------------------------------------------------------
// The thrown crowbar
//-----------------------------------------------------------------------------
class CLevyeProjectile : public CBaseAnimating
{
	DECLARE_CLASS( CLevyeProjectile, CBaseAnimating );
	DECLARE_DATADESC();

public:
	enum State_t
	{
		STATE_FLYING,		// thrown, spinning toward the target
		STATE_FALLING,		// bounced off something it hurt
		STATE_STUCK,		// in a wall, or lying on the floor
		STATE_RETURNING,	// being pulled back to the hand
	};

	static CLevyeProjectile *Create( const Vector &vecOrigin, const Vector &vecDir, CBasePlayer *pOwner, CWeaponCrowbar *pWeapon );

	virtual void	Spawn( void );
	virtual void	Precache( void );
	virtual void	UpdateOnRemove( void );
	virtual unsigned int PhysicsSolidMaskForEntity( void ) const;

	void	FlyTouch( CBaseEntity *pOther );
	void	FlyThink( void );
	void	ReturnThink( void );

	void	StartReturn( void );
	State_t	GetState( void ) const { return m_eState; }
	float	GetCatchTime( void ) const { return m_flReturnStartTime + m_flReturnDuration; }

	// Where it is stuck and which way the surface faces (for the pull and portal steps).
	const Vector &GetStickNormal( void ) const { return m_vecStickNormal; }

	// The point and normal of the world surface it is stuck in, for a portal.
	// False while it flies, or when it is stuck in something that moves.
	bool	GetPortalSpot( Vector &vecHit, Vector &vecNormal );

private:
	void	StickTo( CBaseEntity *pOther, trace_t &tr );
	void	CreateEffects( void );
	void	UpdateEffects( void );
	void	RemoveEffects( void );
	void	Deflect( void );
	void	DamageAlongPath( const Vector &vecFrom, const Vector &vecTo );
	Vector	GetCatchPoint( CBasePlayer *pPlayer );

	State_t					m_eState;
	CHandle<CWeaponCrowbar>	m_hWeapon;
	Vector					m_vecFlightDir;
	Vector					m_vecStickNormal;
	Vector					m_vecReturnStart;
	Vector					m_vecReturnBend;
	float					m_flSpawnTime;
	float					m_flFallStart;
	float					m_flReturnStartTime;
	float					m_flReturnDuration;
	float					m_flNextWhoosh;
	CUtlVector<EHANDLE>		m_ReturnHits;
	CHandle<CSpriteTrail>	m_hTrail;
	CHandle<CSprite>		m_hGlow;
};

LINK_ENTITY_TO_CLASS( levye_projectile, CLevyeProjectile );

BEGIN_DATADESC( CLevyeProjectile )
	DEFINE_ENTITYFUNC( FlyTouch ),
	DEFINE_THINKFUNC( FlyThink ),
	DEFINE_THINKFUNC( ReturnThink ),
END_DATADESC()


CLevyeProjectile *CLevyeProjectile::Create( const Vector &vecOrigin, const Vector &vecDir, CBasePlayer *pOwner, CWeaponCrowbar *pWeapon )
{
	CLevyeProjectile *pLevye = (CLevyeProjectile *)CreateEntityByName( "levye_projectile" );
	if ( !pLevye )
		return NULL;

	QAngle angles;
	VectorAngles( vecDir, angles );
	angles.z += levye_roll_offset.GetFloat();

	UTIL_SetOrigin( pLevye, vecOrigin );
	pLevye->SetAbsAngles( angles );
	pLevye->m_hWeapon = pWeapon;
	pLevye->m_vecFlightDir = vecDir;
	pLevye->Spawn();
	pLevye->SetOwnerEntity( pOwner );
	pLevye->SetAbsVelocity( vecDir * levye_throw_speed.GetFloat() );

	// End over end, like a thrown axe.
	pLevye->SetLocalAngularVelocity( QAngle( levye_spin.GetFloat(), 0, 0 ) );

	pLevye->CreateEffects();
	LevyeFlash( vecOrigin, s_LevyeThrowColor, 120.0f, 0.15f );

	return pLevye;
}


void CLevyeProjectile::Precache( void )
{
	PrecacheModel( LEVYE_MODEL );
	PrecacheModel( LEVYE_TRAIL_SPRITE );
	PrecacheModel( LEVYE_GLOW_SPRITE );

	PrecacheScriptSound( "Weapon_Crowbar.Single" );
	PrecacheScriptSound( "Weapon_Crowbar.Melee_Hit" );
	PrecacheScriptSound( "Weapon_Crowbar.Melee_HitWorld" );
	PrecacheScriptSound( "Weapon_PhysCannon.DryFire" );
}


bool CLevyeProjectile::GetPortalSpot( Vector &vecHit, Vector &vecNormal )
{
	if ( m_eState != STATE_STUCK || GetMoveParent() || m_vecStickNormal == vec3_origin )
		return false;

	// The crowbar's origin is a few units out of the surface: find the surface itself.
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin() + m_vecStickNormal * 16.0f, GetAbsOrigin() - m_vecStickNormal * 32.0f,
		MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.startsolid || tr.fraction >= 1.0f || !tr.m_pEnt || !tr.m_pEnt->IsWorld() )
	{
		if ( levye_portal_debug.GetBool() )
		{
			Msg( "levye_portal: no surface behind the crowbar: startsolid %d frac %.2f ent %s\n",
				tr.startsolid, tr.fraction, tr.m_pEnt ? tr.m_pEnt->GetClassname() : "-" );
		}
		return false;
	}

	vecHit = tr.endpos;
	vecNormal = tr.plane.normal;
	return true;
}


void CLevyeProjectile::Spawn( void )
{
	LevyeMark( "projectile" );
	Precache();

	SetModel( LEVYE_MODEL );
	SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );
	SetSolid( SOLID_BBOX );
	UTIL_SetSize( this, -Vector( 3, 3, 3 ), Vector( 3, 3, 3 ) );
	SetGravity( levye_throw_gravity.GetFloat() );
	UpdateWaterState();

	m_eState = STATE_FLYING;
	m_vecStickNormal = vec3_origin;
	m_flSpawnTime = gpGlobals->curtime;
	m_flFallStart = 0.0f;
	m_flNextWhoosh = gpGlobals->curtime + 0.2f;

	SetTouch( &CLevyeProjectile::FlyTouch );
	SetThink( &CLevyeProjectile::FlyThink );
	SetNextThink( gpGlobals->curtime + 0.05f );
}


void CLevyeProjectile::CreateEffects( void )
{
	if ( !levye_fx.GetBool() )
		return;

	// A streak behind it...
	CSpriteTrail *pTrail = CSpriteTrail::SpriteTrailCreate( LEVYE_TRAIL_SPRITE, GetAbsOrigin(), false );
	if ( pTrail )
	{
		pTrail->FollowEntity( this );
		pTrail->SetTransparency( kRenderTransAdd, s_LevyeThrowColor.r, s_LevyeThrowColor.g, s_LevyeThrowColor.b, 200, kRenderFxNone );
		pTrail->SetStartWidth( 5.0f );
		pTrail->SetEndWidth( 0.5f );
		pTrail->SetLifeTime( 0.15f );
		pTrail->TurnOn();
		m_hTrail = pTrail;
	}

	// ...and a glow on it, which also marks where it is stuck in dark corners.
	CSprite *pGlow = CSprite::SpriteCreate( LEVYE_GLOW_SPRITE, GetAbsOrigin(), false );
	if ( pGlow )
	{
		pGlow->FollowEntity( this );
		pGlow->TurnOn();
		m_hGlow = pGlow;
	}

	UpdateEffects();
}

void CLevyeProjectile::UpdateEffects( void )
{
	const color32 &color = ( m_eState == STATE_RETURNING ) ? s_LevyeReturnColor : s_LevyeThrowColor;

	if ( m_hTrail )
	{
		m_hTrail->SetRenderColor( color.r, color.g, color.b );
	}

	if ( m_hGlow )
	{
		switch ( m_eState )
		{
		case STATE_FLYING:
			m_hGlow->SetTransparency( kRenderTransAdd, color.r, color.g, color.b, 200, kRenderFxNone );
			m_hGlow->SetScale( 0.35f );
			break;

		case STATE_FALLING:
		case STATE_STUCK:
			// A slow pulse where it waits to be called back.
			m_hGlow->SetTransparency( kRenderTransAdd, color.r, color.g, color.b, 110, kRenderFxPulseSlow );
			m_hGlow->SetScale( 0.25f );
			break;

		case STATE_RETURNING:
			m_hGlow->SetTransparency( kRenderTransAdd, color.r, color.g, color.b, 230, kRenderFxNone );
			m_hGlow->SetScale( 0.45f );
			break;
		}
	}
}

void CLevyeProjectile::RemoveEffects( void )
{
	if ( m_hTrail )
	{
		UTIL_Remove( m_hTrail );
		m_hTrail = NULL;
	}

	if ( m_hGlow )
	{
		UTIL_Remove( m_hGlow );
		m_hGlow = NULL;
	}
}


void CLevyeProjectile::UpdateOnRemove( void )
{
	RemoveEffects();

	if ( m_hWeapon )
	{
		m_hWeapon->ClearAnchor( this );
	}

	BaseClass::UpdateOnRemove();
}


unsigned int CLevyeProjectile::PhysicsSolidMaskForEntity( void ) const
{
	// Hit NPCs by their hitboxes, not their big movement boxes.
	return BaseClass::PhysicsSolidMaskForEntity() | CONTENTS_HITBOX;
}


void CLevyeProjectile::FlyTouch( CBaseEntity *pOther )
{
	if ( m_eState != STATE_FLYING )
		return;

	if ( !pOther->IsSolid() || pOther->IsSolidFlagSet( FSOLID_VOLUME_CONTENTS ) )
		return;

	if ( pOther == GetOwnerEntity() )
		return;

	trace_t tr;
	tr = CBaseEntity::GetTouchTrace();

	Vector vecDir = GetAbsVelocity();
	if ( VectorNormalize( vecDir ) < 1.0f )
	{
		vecDir = m_vecFlightDir;
	}
	m_vecFlightDir = vecDir;

	// Nothing to stick into up there: come back on its own.
	if ( tr.surface.flags & SURF_SKY )
	{
		StartReturn();
		return;
	}

	if ( pOther->m_takedamage != DAMAGE_NO )
	{
		ClearMultiDamage();

		CTakeDamageInfo info( this, GetOwnerEntity(), levye_throw_damage.GetFloat(), DMG_CLUB | DMG_NEVERGIB );
		if ( pOther->IsNPC() && GetOwnerEntity() && GetOwnerEntity()->IsPlayer() )
		{
			info.AdjustPlayerDamageInflictedForSkillLevel();
		}
		CalculateMeleeDamageForce( &info, vecDir, tr.endpos, levye_throw_force.GetFloat() );
		info.SetDamagePosition( tr.endpos );
		pOther->DispatchTraceAttack( info, vecDir, &tr );
		ApplyMultiDamage();

		// Glass breaks and the crowbar keeps going.
		if ( pOther->GetCollisionGroup() == COLLISION_GROUP_BREAKABLE_GLASS )
			return;

		// Creatures and props: hurt them and bounce off.
		if ( !pOther->IsBSPModel() )
		{
			EmitSound( "Weapon_Crowbar.Melee_Hit" );
			Deflect();
			return;
		}

		// A breakable brush that just broke: fly on through the hole.
		if ( pOther->m_takedamage == DAMAGE_YES && pOther->GetHealth() <= 0 )
			return;
	}

	StickTo( pOther, tr );
}


void CLevyeProjectile::StickTo( CBaseEntity *pOther, trace_t &tr )
{
	m_eState = STATE_STUCK;

	SetTouch( NULL );
	SetMoveType( MOVETYPE_NONE );
	SetAbsVelocity( vec3_origin );
	SetLocalAngularVelocity( vec3_angle );
	SetCollisionGroup( COLLISION_GROUP_DEBRIS );

	// Point the business end into the surface, whatever the spin was.
	QAngle angles;
	VectorAngles( m_vecFlightDir, angles );
	angles.x += levye_stick_pitch.GetFloat();
	angles.z += levye_roll_offset.GetFloat();
	SetAbsAngles( angles );
	UTIL_SetOrigin( this, tr.endpos + m_vecFlightDir * levye_stick_depth.GetFloat() );

	m_vecStickNormal = tr.plane.normal;

	// Doors, trains, dynamic props: ride along with them.
	if ( pOther && !pOther->IsWorld() )
	{
		SetParent( pOther );
	}

	if ( m_hWeapon )
	{
		m_hWeapon->SetAnchor( GetAbsOrigin(), m_vecStickNormal );
	}

	UpdateEffects();
	LevyeFlash( tr.endpos + tr.plane.normal * 4.0f, s_LevyeThrowColor, 160.0f, 0.25f );

	EmitSound( "Weapon_Crowbar.Melee_HitWorld" );
	UTIL_ImpactTrace( &tr, DMG_CLUB );

	if ( UTIL_PointContents( tr.endpos ) != CONTENTS_WATER )
	{
		g_pEffects->Sparks( tr.endpos );
	}
}


void CLevyeProjectile::Deflect( void )
{
	m_eState = STATE_FALLING;
	m_flFallStart = gpGlobals->curtime;

	SetTouch( NULL );
	SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_BOUNCE );
	SetGravity( 1.0f );
	SetElasticity( 0.35f );
	SetCollisionGroup( COLLISION_GROUP_DEBRIS );

	Vector vecVelocity = m_vecFlightDir * -150.0f;
	vecVelocity.z = 200.0f;
	SetAbsVelocity( vecVelocity );
	SetLocalAngularVelocity( QAngle( -levye_spin.GetFloat() * 0.5f, 0, 0 ) );

	UpdateEffects();
}


void CLevyeProjectile::FlyThink( void )
{
	if ( !m_hWeapon || !GetOwnerEntity() )
	{
		UTIL_Remove( this );
		return;
	}

	if ( m_eState == STATE_FLYING )
	{
		if ( gpGlobals->curtime >= m_flNextWhoosh )
		{
			EmitSound( "Weapon_Crowbar.Single" );
			m_flNextWhoosh = gpGlobals->curtime + 360.0f / MAX( levye_spin.GetFloat(), 90.0f );
		}

		// Thrown into a huge open space: give up and come home.
		if ( gpGlobals->curtime - m_flSpawnTime > 4.0f )
		{
			StartReturn();
			return;
		}
	}
	else if ( m_eState == STATE_FALLING )
	{
		if ( GetGroundEntity() || gpGlobals->curtime - m_flFallStart > 5.0f )
		{
			// Came to rest: lie flat on the floor.
			m_eState = STATE_STUCK;
			SetMoveType( MOVETYPE_NONE );
			SetAbsVelocity( vec3_origin );
			SetLocalAngularVelocity( vec3_angle );

			QAngle angles = GetAbsAngles();
			angles.x = levye_rest_pitch.GetFloat();
			angles.z = levye_roll_offset.GetFloat();
			SetAbsAngles( angles );

			m_vecStickNormal = Vector( 0, 0, 1 );
			m_hWeapon->SetAnchor( GetAbsOrigin(), m_vecStickNormal );
			UpdateEffects();
		}
	}
	else if ( m_eState == STATE_STUCK && GetMoveParent() )
	{
		// Stuck in something that moves: keep the pull target on it.
		m_hWeapon->SetAnchor( GetAbsOrigin(), m_vecStickNormal );
	}

	SetNextThink( gpGlobals->curtime + 0.05f );
}


Vector CLevyeProjectile::GetCatchPoint( CBasePlayer *pPlayer )
{
	Vector vecForward, vecRight, vecUp;
	pPlayer->EyeVectors( &vecForward, &vecRight, &vecUp );
	return pPlayer->Weapon_ShootPosition() + vecForward * 12.0f + vecRight * 8.0f - vecUp * 10.0f;
}


void CLevyeProjectile::StartReturn( void )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwnerEntity() );
	if ( !pOwner )
	{
		UTIL_Remove( this );
		return;
	}

	if ( GetMoveParent() )
	{
		SetParent( NULL );
	}

	// Ripped out of the wall: a burst of sparks, dust and light.
	if ( m_eState == STATE_STUCK && levye_fx.GetBool() && m_vecStickNormal != vec3_origin )
	{
		CDisablePredictionFiltering disabler;
		g_pEffects->Sparks( GetAbsOrigin(), 2, 2, &m_vecStickNormal );
		g_pEffects->Dust( GetAbsOrigin(), m_vecStickNormal, 12.0f, 40.0f );
		EmitSound( "Weapon_Crowbar.Melee_HitWorld" );
	}

	m_eState = STATE_RETURNING;

	if ( m_hWeapon )
	{
		m_hWeapon->ClearAnchor( this );
	}

	UpdateEffects();
	LevyeFlash( GetAbsOrigin(), s_LevyeReturnColor, 180.0f, 0.3f );

	SetTouch( NULL );
	SetGroundEntity( NULL );
	SetMoveType( MOVETYPE_NOCLIP );
	SetSolid( SOLID_NONE );
	SetCollisionGroup( COLLISION_GROUP_DEBRIS );

	m_vecReturnStart = GetAbsOrigin();
	m_flReturnStartTime = gpGlobals->curtime;

	Vector vecTarget = GetCatchPoint( pOwner );
	Vector vecToHand = vecTarget - m_vecReturnStart;
	float flDist = VectorNormalize( vecToHand );
	m_flReturnDuration = clamp( flDist / MAX( levye_return_speed.GetFloat(), 100.0f ), 0.25f, 1.6f );

	// The weapon catches it at this time on both the client and the server.
	if ( m_hWeapon )
	{
		m_hWeapon->SetCatchTime( GetCatchTime() );
	}

	// Bend the path out to the player's right and a little up, so it
	// comes back in an arc instead of a straight line.
	Vector vecRight;
	pOwner->EyeVectors( NULL, &vecRight, NULL );
	Vector vecSide = vecRight - vecToHand * DotProduct( vecRight, vecToHand );
	if ( VectorNormalize( vecSide ) < 0.1f )
	{
		vecSide = Vector( 0, 0, 1 );
	}
	m_vecReturnBend = vecSide * flDist * levye_return_curve.GetFloat() + Vector( 0, 0, flDist * 0.1f );

	// Keep the arc in open space: in a corridor a full bend would send it
	// through the wall, out of sight for most of the way back.
	Vector vecMid = ( m_vecReturnStart + vecTarget ) * 0.5f;
	trace_t trBend;
	UTIL_TraceLine( vecMid, vecMid + m_vecReturnBend, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &trBend );
	if ( trBend.fraction < 1.0f )
	{
		m_vecReturnBend *= MAX( trBend.fraction - 0.25f, 0.0f );
	}

	m_ReturnHits.RemoveAll();

	SetLocalAngularVelocity( QAngle( -levye_spin.GetFloat(), 0, 0 ) );
	EmitSound( "Weapon_Crowbar.Single" );
	m_flNextWhoosh = gpGlobals->curtime + 0.2f;

	SetThink( &CLevyeProjectile::ReturnThink );
	SetNextThink( gpGlobals->curtime );
}


void CLevyeProjectile::ReturnThink( void )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwnerEntity() );
	CWeaponCrowbar *pWeapon = m_hWeapon.Get();
	if ( !pOwner || !pWeapon || !pOwner->IsAlive() )
	{
		UTIL_Remove( this );
		return;
	}

	float dt = gpGlobals->interval_per_tick;
	float t = ( gpGlobals->curtime + dt - m_flReturnStartTime ) / m_flReturnDuration;

	Vector vecTarget = GetCatchPoint( pOwner );
	Vector vecCurrent = GetAbsOrigin();

	// The weapon catches it (and removes us) in its predicted ItemPostFrame.
	// This is only the fallback for when that does not happen, like a holstered crowbar.
	if ( gpGlobals->curtime >= GetCatchTime() + 0.2f )
	{
		if ( pWeapon->IsThrown() )
		{
			pWeapon->DoCatch();
		}
		UTIL_Remove( this );
		return;
	}
	t = MIN( t, 1.0f );

	// Quadratic bezier from where it was to the (moving) hand, eased in so it
	// starts slow and accelerates into the catch.
	float e = t * t;
	float u = 1.0f - e;
	Vector vecControl = ( m_vecReturnStart + vecTarget ) * 0.5f + m_vecReturnBend;
	Vector vecDesired = m_vecReturnStart * ( u * u ) + vecControl * ( 2.0f * u * e ) + vecTarget * ( e * e );

	SetAbsVelocity( ( vecDesired - vecCurrent ) / dt );

	DamageAlongPath( vecCurrent, vecDesired );

	if ( gpGlobals->curtime >= m_flNextWhoosh )
	{
		EmitSound( "Weapon_Crowbar.Single" );
		m_flNextWhoosh = gpGlobals->curtime + 360.0f / MAX( levye_spin.GetFloat(), 90.0f );
	}

	SetNextThink( gpGlobals->curtime + 0.01f );
}


void CLevyeProjectile::DamageAlongPath( const Vector &vecFrom, const Vector &vecTo )
{
	const float flRadius = 36.0f;

	Vector vecMins, vecMaxs;
	VectorMin( vecFrom, vecTo, vecMins );
	VectorMax( vecFrom, vecTo, vecMaxs );
	vecMins -= Vector( flRadius, flRadius, flRadius );
	vecMaxs += Vector( flRadius, flRadius, flRadius );

	CBaseEntity *pList[32];
	int nCount = UTIL_EntitiesInBox( pList, ARRAYSIZE( pList ), vecMins, vecMaxs, FL_NPC | FL_CLIENT );

	Vector vecDir = vecTo - vecFrom;
	VectorNormalize( vecDir );

	for ( int i = 0; i < nCount; i++ )
	{
		CBaseEntity *pEnt = pList[i];
		if ( !pEnt || pEnt == GetOwnerEntity() || !pEnt->IsAlive() || pEnt->m_takedamage == DAMAGE_NO )
			continue;

		EHANDLE hEnt = pEnt;
		if ( m_ReturnHits.Find( hEnt ) != m_ReturnHits.InvalidIndex() )
			continue;

		if ( CalcDistanceToLineSegment( pEnt->WorldSpaceCenter(), vecFrom, vecTo ) > flRadius )
			continue;

		m_ReturnHits.AddToTail( hEnt );

		CTakeDamageInfo info( this, GetOwnerEntity(), levye_return_damage.GetFloat(), DMG_CLUB | DMG_NEVERGIB );
		if ( pEnt->IsNPC() )
		{
			info.AdjustPlayerDamageInflictedForSkillLevel();
		}
		CalculateMeleeDamageForce( &info, vecDir, pEnt->WorldSpaceCenter(), levye_throw_force.GetFloat() );
		info.SetDamagePosition( pEnt->WorldSpaceCenter() );
		pEnt->TakeDamage( info );

		EmitSound( "Weapon_Crowbar.Melee_Hit" );
	}
}

#endif // !CLIENT_DLL


//-----------------------------------------------------------------------------
// CWeaponCrowbar
//-----------------------------------------------------------------------------

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponCrowbar, DT_WeaponCrowbar )

BEGIN_NETWORK_TABLE( CWeaponCrowbar, DT_WeaponCrowbar )
#ifdef CLIENT_DLL
	RecvPropBool( RECVINFO( m_bThrown ) ),
	RecvPropTime( RECVINFO( m_flReleaseTime ) ),
	RecvPropBool( RECVINFO( m_bAnchored ) ),
	RecvPropVector( RECVINFO( m_vecAnchor ) ),
	RecvPropVector( RECVINFO( m_vecAnchorNormal ) ),
	RecvPropInt( RECVINFO( m_iPullState ) ),
	RecvPropTime( RECVINFO( m_flPullDeadline ) ),
	RecvPropTime( RECVINFO( m_flCatchTime ) ),
#else
	SendPropBool( SENDINFO( m_bThrown ) ),
	SendPropTime( SENDINFO( m_flReleaseTime ) ),
	SendPropBool( SENDINFO( m_bAnchored ) ),
	SendPropVector( SENDINFO( m_vecAnchor ), -1, SPROP_COORD ),
	SendPropVector( SENDINFO( m_vecAnchorNormal ), 0, SPROP_NORMAL ),
	SendPropInt( SENDINFO( m_iPullState ), 2, SPROP_UNSIGNED ),
	SendPropTime( SENDINFO( m_flPullDeadline ) ),
	SendPropTime( SENDINFO( m_flCatchTime ) ),
#endif
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponCrowbar )
	DEFINE_PRED_FIELD( m_bThrown, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD_TOL( m_flReleaseTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE, TD_MSECTOLERANCE ),
	// Set by the server when the crowbar sticks or starts back: not errors when they change.
	DEFINE_PRED_FIELD( m_bAnchored, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_vecAnchor, FIELD_VECTOR, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_vecAnchorNormal, FIELD_VECTOR, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_flCatchTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_iPullState, FIELD_INTEGER, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD_TOL( m_flPullDeadline, FIELD_FLOAT, FTYPEDESC_INSENDTABLE, TD_MSECTOLERANCE ),
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_crowbar, CWeaponCrowbar );
PRECACHE_WEAPON_REGISTER( weapon_crowbar );

#ifndef CLIENT_DLL

acttable_t	CWeaponCrowbar::m_acttable[] =
{
	{ ACT_RANGE_ATTACK1,				ACT_RANGE_ATTACK_SLAM, true },
	{ ACT_HL2MP_IDLE,					ACT_HL2MP_IDLE_MELEE,					false },
	{ ACT_HL2MP_RUN,					ACT_HL2MP_RUN_MELEE,					false },
	{ ACT_HL2MP_IDLE_CROUCH,			ACT_HL2MP_IDLE_CROUCH_MELEE,			false },
	{ ACT_HL2MP_WALK_CROUCH,			ACT_HL2MP_WALK_CROUCH_MELEE,			false },
	{ ACT_HL2MP_GESTURE_RANGE_ATTACK,	ACT_HL2MP_GESTURE_RANGE_ATTACK_MELEE,	false },
	{ ACT_HL2MP_GESTURE_RELOAD,			ACT_HL2MP_GESTURE_RELOAD_MELEE,			false },
	{ ACT_HL2MP_JUMP,					ACT_HL2MP_JUMP_MELEE,					false },
};

IMPLEMENT_ACTTABLE(CWeaponCrowbar);

#endif

//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CWeaponCrowbar::CWeaponCrowbar( void )
{
	m_bThrown = false;
	m_flReleaseTime = 0.0f;
	m_bAnchored = false;
	m_vecAnchor.Init();
	m_vecAnchorNormal.Init();
	m_iPullState = LEVYE_PULL_NONE;
	m_flPullDeadline = 0.0f;
	m_flCatchTime = 0.0f;
#ifndef CLIENT_DLL
	m_iNextPortal = LEVYE_PORTAL_BLUE;
	m_flNextPortalTry = 0.0f;
#endif
}

void CWeaponCrowbar::Precache( void )
{
	BaseClass::Precache();

#ifndef CLIENT_DLL
	UTIL_PrecacheOther( "levye_projectile" );
	UTIL_PrecacheOther( "levye_portal" );
#endif
}

//-----------------------------------------------------------------------------
// Purpose: Get the damage amount for the animation we're doing
// Input  : hitActivity - currently played activity
// Output : Damage amount
//-----------------------------------------------------------------------------
float CWeaponCrowbar::GetDamageForActivity( Activity hitActivity )
{
	return 25.0f;
}

//-----------------------------------------------------------------------------
// Purpose: Add in a view kick for this weapon
//-----------------------------------------------------------------------------
void CWeaponCrowbar::AddViewKick( void )
{
	CBasePlayer *pPlayer  = ToBasePlayer( GetOwner() );

	if ( pPlayer == NULL )
		return;

	QAngle punchAng;

	punchAng.x = SharedRandomFloat( "crowbarpax", 1.0f, 2.0f );
	punchAng.y = SharedRandomFloat( "crowbarpay", -2.0f, -1.0f );
	punchAng.z = 0.0f;

	pPlayer->ViewPunch( punchAng );
}


//-----------------------------------------------------------------------------
// Levye: throw and recall
//-----------------------------------------------------------------------------
void CWeaponCrowbar::ItemPostFrame( void )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( pOwner == NULL )
		return;

	// Mid throw swing: let go at the right moment.
	if ( m_flReleaseTime > 0.0f )
	{
		if ( gpGlobals->curtime >= m_flReleaseTime )
		{
			ReleaseThrow();
		}
		return;
	}

	// Flying back: catch it on the tick the server said it arrives.
	if ( m_bThrown && m_flCatchTime > 0.0f && gpGlobals->curtime >= m_flCatchTime )
	{
		DoCatch();
		return;
	}

	// Flying to the crowbar or hanging from it.
	if ( m_iPullState != LEVYE_PULL_NONE )
	{
		PullThink( pOwner );
		return;
	}

	// Hand is empty: call it back, or go to it.
	if ( m_bThrown )
	{
		if ( pOwner->m_afButtonPressed & ( IN_ATTACK2 | IN_RELOAD ) )
		{
			StartRecall();
		}
		else if ( ( pOwner->m_afButtonPressed & IN_ATTACK ) && m_bAnchored )
		{
			StartPull();
		}
		else if ( ( pOwner->m_afButtonPressed & IN_ATTACK3 ) && m_bAnchored )
		{
			OpenPortal();
		}
		return;
	}

	if ( ( pOwner->m_afButtonPressed & IN_ATTACK2 ) && m_flNextSecondaryAttack <= gpGlobals->curtime )
	{
		StartThrow();
		return;
	}

	BaseClass::ItemPostFrame();
}

void CWeaponCrowbar::StartThrow( void )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( pOwner == NULL )
		return;

	m_bThrown = true;
	m_flReleaseTime = gpGlobals->curtime + LEVYE_RELEASE_DELAY;

	SendWeaponAnim( ACT_VM_MISSCENTER );
	WeaponSound( SINGLE );
	pOwner->SetAnimation( PLAYER_ATTACK1 );

	m_flNextPrimaryAttack = gpGlobals->curtime + 0.5f;
	m_flNextSecondaryAttack = gpGlobals->curtime + 0.5f;
}

void CWeaponCrowbar::ReleaseThrow( void )
{
	m_flReleaseTime = 0.0f;
	SetWeaponVisible( false );

#ifdef CLIENT_DLL
	if ( prediction->IsFirstTimePredicted() )
#endif
	{
		LevyeMark( "release" );
	}

#ifndef CLIENT_DLL
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( pOwner == NULL )
		return;

	Vector vecForward, vecRight, vecUp;
	pOwner->EyeVectors( &vecForward, &vecRight, &vecUp );
	Vector vecEye = pOwner->Weapon_ShootPosition();

	// Aim at whatever is under the crosshair...
	trace_t trAim;
	UTIL_TraceLine( vecEye, vecEye + vecForward * MAX_TRACE_LENGTH, MASK_SHOT, pOwner, COLLISION_GROUP_NONE, &trAim );

	// ...from a point near the right hand, without starting inside a wall.
	trace_t trStart;
	Vector vecHand = vecEye + vecForward * 16.0f + vecRight * 6.0f - vecUp * 4.0f;
	UTIL_TraceHull( vecEye, vecHand, -Vector( 3, 3, 3 ), Vector( 3, 3, 3 ), MASK_SOLID, pOwner, COLLISION_GROUP_NONE, &trStart );

	Vector vecDir = trAim.endpos - trStart.endpos;
	if ( trAim.fraction * MAX_TRACE_LENGTH < 64.0f || VectorNormalize( vecDir ) < 1.0f )
	{
		vecDir = vecForward;
	}

	m_hProjectile = CLevyeProjectile::Create( trStart.endpos, vecDir, pOwner, this );
	if ( m_hProjectile == NULL )
	{
		DoCatch();
	}
#endif
}

void CWeaponCrowbar::StartRecall( void )
{
#ifndef CLIENT_DLL
	CLevyeProjectile *pLevye = static_cast<CLevyeProjectile *>( m_hProjectile.Get() );
	if ( pLevye == NULL )
	{
		// Lost it (fell out of the world): just hand it back.
		DoCatch();
		return;
	}

	if ( pLevye->GetState() != CLevyeProjectile::STATE_RETURNING )
	{
		pLevye->StartReturn();
	}
#endif
}

//-----------------------------------------------------------------------------
// Levye: open a portal where the crowbar is stuck, then call it back
//-----------------------------------------------------------------------------
void CWeaponCrowbar::OpenPortal( void )
{
#ifndef CLIENT_DLL
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	CLevyeProjectile *pLevye = static_cast<CLevyeProjectile *>( m_hProjectile.Get() );
	if ( pOwner == NULL || pLevye == NULL || !m_bAnchored )
		return;

	// A search tries hundreds of spots: after a failure, clicking again waits a moment.
	if ( gpGlobals->curtime < m_flNextPortalTry )
		return;

	int nColor = m_iNextPortal;
	CLevyePortal *pOther = static_cast<CLevyePortal *>( m_hPortals[ !nColor ].Get() );

	// Floor and ceiling portals point away from the thrower.
	Vector vecUpHint = pLevye->GetAbsOrigin() - pOwner->GetAbsOrigin();
	vecUpHint.z = 0.0f;
	if ( vecUpHint.Length2D() < 16.0f )
	{
		pOwner->EyeVectors( &vecUpHint );
		vecUpHint.z = 0.0f;
	}

	Vector vecHit, vecNormal, vecCenter;
	QAngle angles;
	if ( !pLevye->GetPortalSpot( vecHit, vecNormal ) ||
		 !LevyePortal_FindPlacement( vecHit, vecNormal, vecUpHint, pOther, vecCenter, angles ) )
	{
		// No room for a portal here: a dry click and a few sparks, the crowbar stays.
		pLevye->EmitSound( "Weapon_PhysCannon.DryFire" );
		CDisablePredictionFiltering disabler;
		g_pEffects->Sparks( pLevye->GetAbsOrigin() );
		m_flNextPortalTry = gpGlobals->curtime + 0.5f;
		return;
	}

	// The third one replaces the older of the two, which is the same color.
	CLevyePortal *pOld = static_cast<CLevyePortal *>( m_hPortals[ nColor ].Get() );
	if ( pOld )
	{
		pOld->Fizzle();
	}

	CLevyePortal *pPortal = CLevyePortal::Create( pOwner, nColor, vecCenter, angles );
	m_hPortals[ nColor ] = pPortal;
	if ( pPortal && pOther )
	{
		pPortal->SetLinked( pOther );
		pOther->SetLinked( pPortal );
	}
	m_iNextPortal = !nColor;

	// Its job there is done: back to the hand.
	StartRecall();
#endif
}

//-----------------------------------------------------------------------------
// Levye: pull yourself to the stuck crowbar (Sekiro)
//-----------------------------------------------------------------------------
Vector CWeaponCrowbar::GetPullTarget( void ) const
{
	// Lying on the floor: run over it and pick it up.
	if ( AnchorIsFloor() )
		return m_vecAnchor.Get() + Vector( 0, 0, 2 );

	// Wall or ceiling: hang with the eyes level with it, a little to its
	// left so the crowbar is in the right hand rather than in the face.
	Vector vecTarget = m_vecAnchor.Get() + m_vecAnchorNormal.Get() * LEVYE_HANG_OFFSET - Vector( 0, 0, LEVYE_HANG_DROP );

	Vector vecFacing = -m_vecAnchorNormal.Get();
	vecFacing.z = 0.0f;
	if ( VectorNormalize( vecFacing ) > 0.5f )
	{
		Vector vecRight = CrossProduct( vecFacing, Vector( 0, 0, 1 ) );
		vecTarget -= vecRight * LEVYE_HANG_SIDE;
	}

	return vecTarget;
}

static bool LevyeStandingOnFloor( CBasePlayer *pPlayer )
{
	trace_t tr;
	UTIL_TraceHull( pPlayer->GetAbsOrigin(), pPlayer->GetAbsOrigin() - Vector( 0, 0, 8 ),
		pPlayer->GetPlayerMins(), pPlayer->GetPlayerMaxs(), MASK_PLAYERSOLID, pPlayer, COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
	return tr.fraction < 1.0f && tr.plane.normal.z > 0.7f;
}

void CWeaponCrowbar::StartPull( void )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( pOwner == NULL || !m_bThrown || !m_bAnchored )
		return;

	float flDist = ( GetPullTarget() - pOwner->GetAbsOrigin() ).Length();

	m_iPullState = LEVYE_PULL_PULLING;
	m_flPullDeadline = gpGlobals->curtime + flDist / MAX( levye_pull_speed.GetFloat(), 100.0f ) + 0.4f;

	WeaponSound( SINGLE );
	pOwner->ViewPunch( QAngle( -3.0f, 0.0f, 0.0f ) );
	pOwner->SetGroundEntity( NULL );
}

void CWeaponCrowbar::EndPull( void )
{
	m_iPullState = LEVYE_PULL_NONE;
	m_flPullDeadline = 0.0f;
}

//-----------------------------------------------------------------------------
// Back in the hand. Runs on the client and the server on the same tick, so
// the view punch, the draw animation and m_bThrown are predicted, not snapped.
//-----------------------------------------------------------------------------
void CWeaponCrowbar::DoCatch( void )
{
	m_bThrown = false;
	m_flReleaseTime = 0.0f;
	m_bAnchored = false;
	m_flCatchTime = 0.0f;
	EndPull();

	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );

#ifndef CLIENT_DLL
	CBaseEntity *pLevye = m_hProjectile.Get();
	m_hProjectile = NULL;
	if ( pLevye )
	{
		UTIL_Remove( pLevye );
	}

	if ( pOwner && levye_fx.GetBool() )
	{
		// A cold flash in the hand and a faint blue tint on the screen.
		Vector vecForward;
		pOwner->EyeVectors( &vecForward );
		LevyeFlash( pOwner->Weapon_ShootPosition() + vecForward * 16.0f, s_LevyeReturnColor, 140.0f, 0.25f );

		color32 tint = s_LevyeReturnColor;
		tint.a = 18;
		UTIL_ScreenFade( pOwner, tint, 0.15f, 0.0f, FFADE_IN );
	}
#endif

	if ( pOwner && pOwner->GetActiveWeapon() == this )
	{
		SetWeaponVisible( true );
		SendWeaponAnim( ACT_VM_DRAW );
		pOwner->ViewPunch( QAngle( 2.0f, -1.5f, 0.0f ) );
		WeaponSound( MELEE_HIT_WORLD );
	}

	m_flNextPrimaryAttack = gpGlobals->curtime + 0.3f;
	m_flNextSecondaryAttack = gpGlobals->curtime + 0.3f;
}

void CWeaponCrowbar::PullThink( CBasePlayer *pOwner )
{
	// Recalled, removed or never stuck: let go.
	if ( !m_bThrown || !m_bAnchored )
	{
		EndPull();
		return;
	}

	Vector vecDelta = GetPullTarget() - pOwner->GetAbsOrigin();
	float flDist = vecDelta.Length();

	if ( m_iPullState == LEVYE_PULL_PULLING )
	{
		bool bArrived = flDist < 24.0f;
		if ( !bArrived && gpGlobals->curtime > m_flPullDeadline )
		{
			// Could not get all the way: fine if the crowbar is within reach
			// (a low one pulls us to the floor under the hang point).
			Vector vecChest = pOwner->GetAbsOrigin() + Vector( 0, 0, 36 );
			if ( flDist > 64.0f && ( m_vecAnchor.Get() - vecChest ).Length() > 80.0f )
			{
				// Got stuck on something on the way.
				EndPull();
				return;
			}
			bArrived = true;
		}

		if ( bArrived )
		{
			// On the floor or low enough to stand under it: no hanging, just take it.
			if ( AnchorIsFloor() || LevyeStandingOnFloor( pOwner ) )
			{
				// Keep a little of the run and take the crowbar.
				Vector vecVel = pOwner->GetAbsVelocity();
				vecVel.z = 0.0f;
				if ( VectorNormalize( vecVel ) > 0.0f )
				{
					vecVel *= 250.0f;
				}
				pOwner->SetAbsVelocity( vecVel );
				DoCatch();
			}
			else
			{
				m_iPullState = LEVYE_PULL_HANGING;
				pOwner->SetAbsVelocity( vec3_origin );
				pOwner->ViewPunch( QAngle( 4.0f, 0.0f, 0.0f ) );
				WeaponSound( MELEE_HIT_WORLD );
			}
			return;
		}

		Vector vecVel = vecDelta * ( levye_pull_speed.GetFloat() / flDist );

		// Ease into the last stretch instead of slamming into the wall.
		if ( flDist < 96.0f )
		{
			vecVel *= MAX( flDist / 96.0f, 0.35f );
		}

		// Pulling down must not turn into fall damage.
		vecVel.z = MAX( vecVel.z, -450.0f );

		pOwner->SetGroundEntity( NULL );
		pOwner->SetAbsVelocity( vecVel );
		pOwner->m_Local.m_flFallVelocity = 0.0f;
		return;
	}

	// Hanging from the crowbar.
	int nPressed = pOwner->m_afButtonPressed;

	if ( nPressed & IN_JUMP )
	{
		// Kick off the wall the way we look (but never into it) and take the crowbar along.
		Vector vecOut = m_vecAnchorNormal.Get();
		vecOut.z = 0.0f;
		VectorNormalize( vecOut );

		Vector vecFwd;
		AngleVectors( pOwner->EyeAngles(), &vecFwd );
		vecFwd.z = 0.0f;
		VectorNormalize( vecFwd );
		float flInto = DotProduct( vecFwd, vecOut );
		if ( flInto < 0.0f )
		{
			vecFwd -= vecOut * flInto;
		}

		pOwner->SetAbsVelocity( vecFwd * 220.0f + vecOut * 120.0f + Vector( 0, 0, levye_jump_off.GetFloat() ) );
		WeaponSound( SINGLE );
		DoCatch();
		return;
	}

	if ( nPressed & ( IN_DUCK | IN_ATTACK2 | IN_RELOAD ) )
	{
		// Let go: drop down with the crowbar in hand.
		Vector vecOut = m_vecAnchorNormal.Get();
		vecOut.z = 0.0f;
		pOwner->SetAbsVelocity( vecOut * 60.0f );
		DoCatch();
		return;
	}

	// Hold on: a stiff spring to the hang point cancels gravity.
	Vector vecHold = vecDelta * 10.0f;
	if ( vecHold.Length() > 400.0f )
	{
		vecHold *= 400.0f / vecHold.Length();
	}
	pOwner->SetGroundEntity( NULL );
	pOwner->SetAbsVelocity( vecHold );
	pOwner->m_Local.m_flFallVelocity = 0.0f;
}

bool CWeaponCrowbar::Deploy( void )
{
	bool bResult = BaseClass::Deploy();

	// Switched back to the crowbar while it is still out there: empty hand.
	if ( m_bThrown )
	{
		SetWeaponVisible( false );
	}

	return bResult;
}

bool CWeaponCrowbar::Holster( CBaseCombatWeapon *pSwitchingTo )
{
	// Switching away mid swing cancels the throw.
	if ( m_flReleaseTime > 0.0f )
	{
		m_flReleaseTime = 0.0f;
		m_bThrown = false;
	}

	// ...and lets go of a pull or a hang (the crowbar stays where it is).
	EndPull();

	return BaseClass::Holster( pSwitchingTo );
}

#ifndef CLIENT_DLL
void CWeaponCrowbar::SetAnchor( const Vector &vecPos, const Vector &vecNormal )
{
	m_bAnchored = true;
	m_vecAnchor = vecPos;
	m_vecAnchorNormal = vecNormal;
}

void CWeaponCrowbar::ClearAnchor( CBaseEntity *pFrom )
{
	// An old crowbar going away must not clear the anchor of the current one.
	if ( m_hProjectile.Get() && m_hProjectile.Get() != pFrom )
		return;

	m_bAnchored = false;
}

void CWeaponCrowbar::UpdateOnRemove( void )
{
	if ( m_hProjectile != NULL )
	{
		UTIL_Remove( m_hProjectile.Get() );
		m_hProjectile = NULL;
	}

	// The portals go with the crowbar that opened them (on death, for one).
	for ( int i = 0; i < ARRAYSIZE( m_hPortals ); i++ )
	{
		CLevyePortal *pPortal = static_cast<CLevyePortal *>( m_hPortals[i].Get() );
		if ( pPortal )
		{
			pPortal->Fizzle();
		}
		m_hPortals[i] = NULL;
	}

	BaseClass::UpdateOnRemove();
}


//-----------------------------------------------------------------------------
// Test commands. They work from the server console and RCON, where there is
// no command client, by falling back to player 1.
//-----------------------------------------------------------------------------
static CBasePlayer *LevyeTestPlayer( void )
{
	CBasePlayer *pPlayer = UTIL_GetCommandClient();
	return pPlayer ? pPlayer : UTIL_PlayerByIndex( 1 );
}

CON_COMMAND_F( levye_test, "Throw the crowbar, or call it back if it is out (for testing)", FCVAR_CHEAT )
{
	CBasePlayer *pPlayer = LevyeTestPlayer();
	CWeaponCrowbar *pCrowbar = pPlayer ? dynamic_cast<CWeaponCrowbar *>( pPlayer->GetActiveWeapon() ) : NULL;
	if ( !pCrowbar )
	{
		Msg( "levye_test: no crowbar in hand\n" );
		return;
	}

	if ( pCrowbar->IsThrown() )
		pCrowbar->StartRecall();
	else
		pCrowbar->StartThrow();
}

CON_COMMAND_F( levye_pull, "Pull yourself to the stuck crowbar (for testing)", FCVAR_CHEAT )
{
	CBasePlayer *pPlayer = LevyeTestPlayer();
	CWeaponCrowbar *pCrowbar = pPlayer ? dynamic_cast<CWeaponCrowbar *>( pPlayer->GetActiveWeapon() ) : NULL;
	if ( !pCrowbar || !pCrowbar->IsAnchored() )
	{
		Msg( "levye_pull: no stuck crowbar\n" );
		return;
	}

	pCrowbar->StartPull();
}

CON_COMMAND_F( levye_portal, "Open a portal where the crowbar is stuck (for testing)", FCVAR_CHEAT )
{
	CBasePlayer *pPlayer = LevyeTestPlayer();
	CWeaponCrowbar *pCrowbar = pPlayer ? dynamic_cast<CWeaponCrowbar *>( pPlayer->GetActiveWeapon() ) : NULL;
	if ( !pCrowbar || !pCrowbar->IsAnchored() )
	{
		Msg( "levye_portal: no stuck crowbar\n" );
		return;
	}

	pCrowbar->OpenPortal();
}

CON_COMMAND_F( levye_aim, "levye_aim <pitch> <yaw> [x y z]: turn the player, and teleport if a position is given", FCVAR_CHEAT )
{
	CBasePlayer *pPlayer = LevyeTestPlayer();
	if ( !pPlayer || args.ArgC() < 3 )
	{
		Msg( "levye_aim <pitch> <yaw> [x y z]\n" );
		return;
	}

	if ( args.ArgC() >= 6 )
	{
		Vector vecPos( atof( args[3] ), atof( args[4] ), atof( args[5] ) );
		pPlayer->Teleport( &vecPos, NULL, &vec3_origin );
	}

	pPlayer->SnapEyeAngles( QAngle( atof( args[1] ), atof( args[2] ), 0 ) );
}

CON_COMMAND_F( levye_info, "State of the player, the crowbars and the portals (for testing)", FCVAR_CHEAT )
{
	CBasePlayer *pPlayer = LevyeTestPlayer();
	if ( pPlayer )
	{
		Vector vecEye = pPlayer->EyePosition();
		QAngle angEye = pPlayer->EyeAngles();
		CBaseCombatWeapon *pWeapon = pPlayer->GetActiveWeapon();
		CWeaponCrowbar *pCrowbar = dynamic_cast<CWeaponCrowbar *>( pWeapon );
		Vector vecOrigin = pPlayer->GetAbsOrigin();
		Vector vecVel = pPlayer->GetAbsVelocity();
		Msg( "player origin (%.0f %.0f %.0f) eye z %.0f ang (%.1f %.1f) vel (%.0f %.0f %.0f) ground %d weapon %s thrown %d\n",
			vecOrigin.x, vecOrigin.y, vecOrigin.z, vecEye.z, angEye.x, angEye.y, vecVel.x, vecVel.y, vecVel.z,
			pPlayer->GetGroundEntity() != NULL, pWeapon ? pWeapon->GetClassname() : "-", pCrowbar ? pCrowbar->IsThrown() : -1 );
		if ( pCrowbar )
		{
			const Vector &a = pCrowbar->GetAnchor();
			Msg( "crowbar anchored %d anchor (%.0f %.0f %.0f) pull %d\n", pCrowbar->IsAnchored(), a.x, a.y, a.z, pCrowbar->GetPullState() );
		}
	}

	static const char *s_States[] = { "FLYING", "FALLING", "STUCK", "RETURNING" };
	CBaseEntity *pEnt = NULL;
	while ( ( pEnt = gEntList.FindEntityByClassname( pEnt, "levye_projectile" ) ) != NULL )
	{
		CLevyeProjectile *pLevye = static_cast<CLevyeProjectile *>( pEnt );
		Vector o = pLevye->GetAbsOrigin();
		QAngle a = pLevye->GetAbsAngles();
		Vector n = pLevye->GetStickNormal();
		Msg( "levye_projectile #%d %s origin (%.0f %.0f %.0f) angles (%.0f %.0f %.0f) normal (%.2f %.2f %.2f) parent %s\n",
			pLevye->entindex(), s_States[ pLevye->GetState() ], o.x, o.y, o.z, a.x, a.y, a.z, n.x, n.y, n.z,
			pLevye->GetMoveParent() ? pLevye->GetMoveParent()->GetClassname() : "-" );
		Vector vecMins, vecMaxs;
		modelinfo->GetModelBounds( pLevye->GetModel(), vecMins, vecMaxs );
		Msg( "  model bounds (%.1f %.1f %.1f) - (%.1f %.1f %.1f)\n", vecMins.x, vecMins.y, vecMins.z, vecMaxs.x, vecMaxs.y, vecMaxs.z );
	}

	for ( int i = 0; i < CLevyePortal::GetPortalCount(); i++ )
	{
		CLevyePortal *pPortal = CLevyePortal::GetPortal( i );
		Vector o = pPortal->GetAbsOrigin();
		QAngle a = pPortal->GetAbsAngles();
		Vector f;
		pPortal->GetBasis( &f, NULL, NULL );
		Msg( "levye_portal #%d %s origin (%.0f %.0f %.0f) angles (%.0f %.0f %.0f) normal (%.2f %.2f %.2f) linked #%d\n",
			pPortal->entindex(), pPortal->GetColorIndex() == LEVYE_PORTAL_BLUE ? "blue" : "orange",
			o.x, o.y, o.z, a.x, a.y, a.z, f.x, f.y, f.z, pPortal->GetLinked() ? pPortal->GetLinked()->entindex() : -1 );
	}
}
#endif



#ifndef CLIENT_DLL
//-----------------------------------------------------------------------------
// Animation event handlers
//-----------------------------------------------------------------------------
void CWeaponCrowbar::HandleAnimEventMeleeHit( animevent_t *pEvent, CBaseCombatCharacter *pOperator )
{
	// Trace up or down based on where the enemy is...
	// But only if we're basically facing that direction
	Vector vecDirection;
	AngleVectors( GetAbsAngles(), &vecDirection );

	Vector vecEnd;
	VectorMA( pOperator->Weapon_ShootPosition(), 50, vecDirection, vecEnd );
	CBaseEntity *pHurt = pOperator->CheckTraceHullAttack( pOperator->Weapon_ShootPosition(), vecEnd, 
		Vector(-16,-16,-16), Vector(36,36,36), GetDamageForActivity( GetActivity() ), DMG_CLUB, 0.75 );
	
	// did I hit someone?
	if ( pHurt )
	{
		// play sound
		WeaponSound( MELEE_HIT );

		// Fake a trace impact, so the effects work out like a player's crowbaw
		trace_t traceHit;
		UTIL_TraceLine( pOperator->Weapon_ShootPosition(), pHurt->GetAbsOrigin(), MASK_SHOT_HULL, pOperator, COLLISION_GROUP_NONE, &traceHit );
		ImpactEffect( traceHit );
	}
	else
	{
		WeaponSound( MELEE_MISS );
	}
}


//-----------------------------------------------------------------------------
// Animation event
//-----------------------------------------------------------------------------
void CWeaponCrowbar::Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator )
{
	switch( pEvent->event )
	{
	case EVENT_WEAPON_MELEE_HIT:
		HandleAnimEventMeleeHit( pEvent, pOperator );
		break;

	default:
		BaseClass::Operator_HandleAnimEvent( pEvent, pOperator );
		break;
	}
}

//-----------------------------------------------------------------------------
// Attempt to lead the target (needed because citizens can't hit manhacks with the crowbar!)
//-----------------------------------------------------------------------------
ConVar sk_crowbar_lead_time( "sk_crowbar_lead_time", "0.9" );

int CWeaponCrowbar::WeaponMeleeAttack1Condition( float flDot, float flDist )
{
	// Attempt to lead the target (needed because citizens can't hit manhacks with the crowbar!)
	CAI_BaseNPC *pNPC	= GetOwner()->MyNPCPointer();
	CBaseEntity *pEnemy = pNPC->GetEnemy();
	if (!pEnemy)
		return COND_NONE;

	Vector vecVelocity;
	vecVelocity = pEnemy->GetSmoothedVelocity( );

	// Project where the enemy will be in a little while
	float dt = sk_crowbar_lead_time.GetFloat();
	dt += SharedRandomFloat( "crowbarmelee1", -0.3f, 0.2f );
	if ( dt < 0.0f )
		dt = 0.0f;

	Vector vecExtrapolatedPos;
	VectorMA( pEnemy->WorldSpaceCenter(), dt, vecVelocity, vecExtrapolatedPos );

	Vector vecDelta;
	VectorSubtract( vecExtrapolatedPos, pNPC->WorldSpaceCenter(), vecDelta );

	if ( fabs( vecDelta.z ) > 70 )
	{
		return COND_TOO_FAR_TO_ATTACK;
	}

	Vector vecForward = pNPC->BodyDirection2D( );
	vecDelta.z = 0.0f;
	float flExtrapolatedDist = Vector2DNormalize( vecDelta.AsVector2D() );
	if ((flDist > 64) && (flExtrapolatedDist > 64))
	{
		return COND_TOO_FAR_TO_ATTACK;
	}

	float flExtrapolatedDot = DotProduct2D( vecDelta.AsVector2D(), vecForward.AsVector2D() );
	if ((flDot < 0.7) && (flExtrapolatedDot < 0.7))
	{
		return COND_NOT_FACING_ATTACK;
	}

	return COND_CAN_MELEE_ATTACK1;
}

#endif



//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CWeaponCrowbar::Drop( const Vector &vecVelocity )
{
#ifndef CLIENT_DLL
	UTIL_Remove( this );
#endif
}

float CWeaponCrowbar::GetRange( void )
{
	return	CROWBAR_RANGE;	
}

float CWeaponCrowbar::GetFireRate( void )
{
	return	CROWBAR_REFIRE;	
}


