#pragma once

#include "panorama/controls/panel2d.h"
#include "inputsystem/mobileinput.h"

class CUserCmd;

void MobileTouchInitialize( CreateInterfaceFn factory );
void MobileTouchFrame();
void MobileTouchMove( CUserCmd *cmd );
unsigned int MobileTouchButtons();

class CCSGO_TouchHud : public panorama::CPanel2D
{
    DECLARE_PANEL2D( CCSGO_TouchHud, panorama::CPanel2D );
public:
    CCSGO_TouchHud( panorama::CPanel2D *parent, const char *id );
    ~CCSGO_TouchHud();
    void Frame();
    void Move( CUserCmd *cmd );
    void SetInputSource( IMobileInputSource *input ) { m_input = input; }
    unsigned int Buttons() const { return m_enabled ? m_buttons : 0; }
private:
    enum Control { CONTROL_LOOK = -1, CONTROL_NONE = -2, CONTROL_MOVE = 0, CONTROL_FIRE, CONTROL_AIM, CONTROL_JUMP, CONTROL_USE, CONTROL_RELOAD, CONTROL_BUY };
    struct FingerState { bool active; int64_t id; int control; float x,y; };
    void ClearTouches();
    void SetGameMode( bool enabled );
    int HitControl( float x, float y ) const;
    void UpdateAxes();
    IMobileInputSource *m_input;
    FingerState m_fingers[10];
    unsigned int m_buttons;
    unsigned char m_buttonRefs[5];
    float m_moveX,m_moveY,m_lookX,m_lookY;
    bool m_enabled;
};
