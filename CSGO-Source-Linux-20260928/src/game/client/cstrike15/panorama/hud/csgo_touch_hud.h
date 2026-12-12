#pragma once

#include "panorama/controls/panel2d.h"
#include "inputsystem/mobileinput.h"
#include "touch_hud_controls.h"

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
    unsigned int Buttons() const { return m_enabled && !m_editing ? m_buttons : 0; }
private:
    enum Control { CONTROL_LOOK = -1, CONTROL_NONE = -2, CONTROL_MOVE = 0, CONTROL_FIRE, CONTROL_AIM, CONTROL_JUMP, CONTROL_USE, CONTROL_RELOAD, CONTROL_BUY, CONTROL_ESC, CONTROL_CTRL, CONTROL_C, CONTROL_Q, CONTROL_U, CONTROL_TAB, CONTROL_T, CONTROL_L, CONTROL_M, CONTROL_EDIT, CONTROL_SAVE, CONTROL_RESET, CONTROL_1, CONTROL_2, CONTROL_3, CONTROL_4, CONTROL_5, CONTROL_6, CONTROL_7, CONTROL_8, CONTROL_MOUSE1, CONTROL_MOUSE2, CONTROL_COUNT };
    struct FingerState { bool active; int64_t id; int control; float x,y; };
    struct EditSelection { int64_t moveFinger; int64_t resizeFinger; int control; float x,y,w,h; };
    void ClearTouches();
    void SetGameMode( bool enabled );
    int HitControl( float x, float y ) const;
    void UpdateAxes();
    void ActivateControl( int control );
    void ReleaseControl( int control );
    IMobileInputSource *m_input;
    FingerState m_fingers[10];
    unsigned int m_buttons;
    unsigned char m_buttonRefs[6];
    char m_releaseCommands[CONTROL_COUNT][256];
    float m_moveX,m_moveY,m_lookX,m_lookY;
    bool m_enabled;
    bool m_layoutLoaded;
    bool m_editing;
    bool m_skipModeReset;
    EditSelection m_editSelection;
};
