//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Crowbar. Levye mod: right click throws it, it sticks where it
//          lands, right click (or reload) pulls it back to the hand.
//          While it is stuck, left click pulls the player to it (Sekiro);
//          on a wall the player hangs from it until jump or duck. Middle
//          click opens a portal there (levye_portal.h) and calls it back.
//
//=============================================================================//

#ifndef HL2MP_WEAPON_CROWBAR_H
#define HL2MP_WEAPON_CROWBAR_H
#pragma once


#include "weapon_hl2mpbasehlmpcombatweapon.h"
#include "weapon_hl2mpbasebasebludgeon.h"


#ifdef CLIENT_DLL
#define CWeaponCrowbar C_WeaponCrowbar
#endif

enum
{
	LEVYE_PULL_NONE = 0,
	LEVYE_PULL_PULLING,		// flying toward the stuck crowbar
	LEVYE_PULL_HANGING,		// holding on to it on a wall or ceiling
};

//-----------------------------------------------------------------------------
// CWeaponCrowbar
//-----------------------------------------------------------------------------

class CWeaponCrowbar : public CBaseHL2MPBludgeonWeapon
{
public:
	DECLARE_CLASS( CWeaponCrowbar, CBaseHL2MPBludgeonWeapon );

	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

#ifndef CLIENT_DLL
	DECLARE_ACTTABLE();
#endif

	CWeaponCrowbar();

	virtual void	Precache( void );

	float		GetRange( void );
	float		GetFireRate( void );

	void		AddViewKick( void );
	float		GetDamageForActivity( Activity hitActivity );
	void		SecondaryAttack( void )	{	return;	}

	virtual void	ItemPostFrame( void );
	virtual bool	Deploy( void );
	virtual bool	Holster( CBaseCombatWeapon *pSwitchingTo = NULL );

	void		Drop( const Vector &vecVelocity );

	// Levye: true from the start of the throw until the crowbar is back in the hand.
	bool		IsThrown( void ) const { return m_bThrown; }
	bool		IsAnchored( void ) const { return m_bAnchored; }
	int			GetPullState( void ) const { return m_iPullState; }
	const Vector &GetAnchor( void ) const { return m_vecAnchor.Get(); }

	// Animation event
#ifndef CLIENT_DLL
	virtual void Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator );
	void HandleAnimEventMeleeHit( animevent_t *pEvent, CBaseCombatCharacter *pOperator );
	int WeaponMeleeAttack1Condition( float flDot, float flDist );

	virtual void	UpdateOnRemove( void );

	// The thrown crowbar reports where it is stuck, so the client can predict the pull.
	void		SetAnchor( const Vector &vecPos, const Vector &vecNormal );
	void		ClearAnchor( CBaseEntity *pFrom );

	// ...and when it will be back in the hand, so the client can predict the catch.
	void		SetCatchTime( float flTime ) { m_flCatchTime = flTime; }
#endif

	CWeaponCrowbar( const CWeaponCrowbar & );

	// Public so the levye_* test console commands can drive them without input.
	void		StartThrow( void );
	void		StartRecall( void );
	void		StartPull( void );
	void		OpenPortal( void );		// middle click: a portal where it is stuck, then recall

	// Back in the hand: from the weapon's own predicted catch, and from the flying crowbar
	// on the server when that did not happen (crowbar holstered, projectile lost).
	void		DoCatch( void );

private:
	void		ReleaseThrow( void );

	void		PullThink( CBasePlayer *pOwner );
	void		EndPull( void );
	Vector		GetPullTarget( void ) const;
	bool		AnchorIsFloor( void ) const { return m_vecAnchorNormal.Get().z > 0.7f; }

	CNetworkVar( bool,	m_bThrown );
	CNetworkVar( float,	m_flReleaseTime );	// > 0 while the throw swing is winding up

	CNetworkVar( bool,	m_bAnchored );		// the thrown crowbar is stuck somewhere
	CNetworkVector( m_vecAnchor );
	CNetworkVector( m_vecAnchorNormal );
	CNetworkVar( int,	m_iPullState );
	CNetworkVar( float,	m_flPullDeadline );
	CNetworkVar( float,	m_flCatchTime );		// > 0 while the crowbar is flying back

#ifndef CLIENT_DLL
	EHANDLE		m_hProjectile;
	EHANDLE		m_hPortals[2];		// blue, orange (levye_portal)
	int			m_iNextPortal;		// the color the next one opens in
	float		m_flNextPortalTry;	// after a failed portal, the next search waits until then
#endif
};


#endif // HL2MP_WEAPON_CROWBAR_H
