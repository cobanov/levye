//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose:		Crowbar - an old favorite
//
//				Levye mod: right click throws the crowbar. It spins through
//				the air, hurts what it hits and sticks into walls. Right click
//				(or reload) pulls it back along a curve, hitting anything on
//				the way, until it lands back in the hand.
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"
#include "hl2mp/weapon_crowbar.h"
#include "weapon_hl2mpbasehlmpcombatweapon.h"
#include "gamerules.h"
#include "ammodef.h"
#include "mathlib/mathlib.h"
#include "in_buttons.h"
#include "vstdlib/random.h"
#include "npcevent.h"

#if defined( CLIENT_DLL )
	#include "c_hl2mp_player.h"
#else
	#include "hl2mp_player.h"
	#include "ai_basenpc.h"
	#include "IEffects.h"
#endif


// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define	CROWBAR_RANGE	75.0f
#define	CROWBAR_REFIRE	0.4f

#define LEVYE_RELEASE_DELAY	0.12f	// from the start of the throw swing to letting go
#define LEVYE_MODEL			"models/weapons/w_crowbar.mdl"


#ifndef CLIENT_DLL

//-----------------------------------------------------------------------------
// Tuning. Server side, change them live from the console.
//-----------------------------------------------------------------------------
ConVar levye_throw_speed( "levye_throw_speed", "1800", FCVAR_NONE, "Firlatilan levyenin hizi (birim/sn)" );
ConVar levye_throw_gravity( "levye_throw_gravity", "0.2", FCVAR_NONE, "Ucan levyenin yercekimi carpani" );
ConVar levye_throw_damage( "levye_throw_damage", "75", FCVAR_NONE, "Firlatilan levyenin hasari" );
ConVar levye_throw_force( "levye_throw_force", "1.5", FCVAR_NONE, "Isabette itme kuvveti carpani" );
ConVar levye_return_damage( "levye_return_damage", "40", FCVAR_NONE, "Geri donerken yoldakilere verdigi hasar" );
ConVar levye_return_speed( "levye_return_speed", "1800", FCVAR_NONE, "Geri donus hizi (birim/sn, sureyi belirler)" );
ConVar levye_return_curve( "levye_return_curve", "0.3", FCVAR_NONE, "Donus yayinin yana sapmasi (mesafenin orani)" );
ConVar levye_spin( "levye_spin", "1440", FCVAR_NONE, "Donme hizi (derece/sn)" );
ConVar levye_roll_offset( "levye_roll_offset", "0", FCVAR_NONE, "Modelin uzun ekseni icin roll duzeltmesi" );
ConVar levye_stick_pitch( "levye_stick_pitch", "0", FCVAR_NONE, "Saplaninca eklenen pitch (ucu duvara baksin diye)" );
ConVar levye_stick_depth( "levye_stick_depth", "0", FCVAR_NONE, "Saplaninca ucus yonunde ileri kaydirma (birim)" );
ConVar levye_rest_pitch( "levye_rest_pitch", "0", FCVAR_NONE, "Yere dusunce yatis pitch'i" );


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
	virtual unsigned int PhysicsSolidMaskForEntity( void ) const;

	void	FlyTouch( CBaseEntity *pOther );
	void	FlyThink( void );
	void	ReturnThink( void );

	void	StartReturn( void );
	State_t	GetState( void ) const { return m_eState; }

	// Where it is stuck and which way the surface faces (for the pull and portal steps).
	const Vector &GetStickNormal( void ) const { return m_vecStickNormal; }

private:
	void	StickTo( CBaseEntity *pOther, trace_t &tr );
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

	return pLevye;
}


void CLevyeProjectile::Precache( void )
{
	PrecacheModel( LEVYE_MODEL );

	PrecacheScriptSound( "Weapon_Crowbar.Single" );
	PrecacheScriptSound( "Weapon_Crowbar.Melee_Hit" );
	PrecacheScriptSound( "Weapon_Crowbar.Melee_HitWorld" );
}


void CLevyeProjectile::Spawn( void )
{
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
		}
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

	m_eState = STATE_RETURNING;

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

	if ( t >= 1.0f || ( vecTarget - vecCurrent ).LengthSqr() < 40.0f * 40.0f )
	{
		pWeapon->OnLevyeCaught();
		UTIL_Remove( this );
		return;
	}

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
#else
	SendPropBool( SENDINFO( m_bThrown ) ),
	SendPropTime( SENDINFO( m_flReleaseTime ) ),
#endif
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponCrowbar )
	DEFINE_PRED_FIELD( m_bThrown, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD_TOL( m_flReleaseTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE, TD_MSECTOLERANCE ),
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
}

void CWeaponCrowbar::Precache( void )
{
	BaseClass::Precache();

#ifndef CLIENT_DLL
	UTIL_PrecacheOther( "levye_projectile" );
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

	// Hand is empty: the only thing to do is call it back.
	if ( m_bThrown )
	{
		if ( pOwner->m_afButtonPressed & ( IN_ATTACK2 | IN_RELOAD ) )
		{
			StartRecall();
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
		OnLevyeCaught();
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
		OnLevyeCaught();
		return;
	}

	if ( pLevye->GetState() != CLevyeProjectile::STATE_RETURNING )
	{
		pLevye->StartReturn();
	}
#endif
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

	return BaseClass::Holster( pSwitchingTo );
}

#ifndef CLIENT_DLL
void CWeaponCrowbar::OnLevyeCaught( void )
{
	m_hProjectile = NULL;
	m_bThrown = false;
	m_flReleaseTime = 0.0f;

	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( pOwner && pOwner->GetActiveWeapon() == this )
	{
		SetWeaponVisible( true );
		SendWeaponAnim( ACT_VM_DRAW );
		pOwner->ViewPunch( QAngle( 2.0f, -1.5f, 0.0f ) );
		EmitSound( "Weapon_Crowbar.Melee_HitWorld" );
	}

	m_flNextPrimaryAttack = gpGlobals->curtime + 0.3f;
	m_flNextSecondaryAttack = gpGlobals->curtime + 0.3f;
}

void CWeaponCrowbar::UpdateOnRemove( void )
{
	if ( m_hProjectile != NULL )
	{
		UTIL_Remove( m_hProjectile.Get() );
		m_hProjectile = NULL;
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

CON_COMMAND_F( levye_test, "Levyeyi firlat; firlatilmissa geri cagir (test icin)", FCVAR_CHEAT )
{
	CBasePlayer *pPlayer = LevyeTestPlayer();
	CWeaponCrowbar *pCrowbar = pPlayer ? dynamic_cast<CWeaponCrowbar *>( pPlayer->GetActiveWeapon() ) : NULL;
	if ( !pCrowbar )
	{
		Msg( "levye_test: elde levye yok\n" );
		return;
	}

	if ( pCrowbar->IsThrown() )
		pCrowbar->StartRecall();
	else
		pCrowbar->StartThrow();
}

CON_COMMAND_F( levye_aim, "levye_aim <pitch> <yaw> [x y z]: oyuncuyu cevir, istenirse isinla", FCVAR_CHEAT )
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

CON_COMMAND( levye_info, "Oyuncunun ve ucan levyelerin durumu" )
{
	CBasePlayer *pPlayer = LevyeTestPlayer();
	if ( pPlayer )
	{
		Vector vecEye = pPlayer->EyePosition();
		QAngle angEye = pPlayer->EyeAngles();
		CBaseCombatWeapon *pWeapon = pPlayer->GetActiveWeapon();
		CWeaponCrowbar *pCrowbar = dynamic_cast<CWeaponCrowbar *>( pWeapon );
		Msg( "player eye (%.0f %.0f %.0f) ang (%.1f %.1f) weapon %s thrown %d\n",
			vecEye.x, vecEye.y, vecEye.z, angEye.x, angEye.y,
			pWeapon ? pWeapon->GetClassname() : "-", pCrowbar ? pCrowbar->IsThrown() : -1 );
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


