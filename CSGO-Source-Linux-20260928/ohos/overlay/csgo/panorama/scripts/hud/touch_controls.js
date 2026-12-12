'use strict';
(function () {
    var root = $.GetContextPanel().FindChildTraverse('TouchControls');
    if (!root) return;
    var controls = [
        { id: 'Move', label: 'MOVE', x: .04, y: .57, w: .28, h: .36 },
        { id: 'Aim', label: 'ALT', x: .81, y: .24, w: .10, h: .20 },
        { id: 'Jump', label: 'JUMP', x: .57, y: .78, w: .10, h: .18 },
        { id: 'Use', label: 'USE', x: .40, y: .08, w: .09, h: .17 },
        { id: 'Reload', label: 'R', x: .62, y: .08, w: .09, h: .17 },
        { id: 'Buy', label: 'B', x: .84, y: .08, w: .09, h: .17 },
        { id: 'Esc', label: 'ESC', x: .01, y: .02, w: .07, h: .10 },
        { id: 'Ctrl', label: 'CTRL', x: .69, y: .78, w: .09, h: .18 },
        { id: 'C', label: 'C', x: .51, y: .08, w: .09, h: .12 },
        { id: 'Q', label: 'Q', x: .33, y: .78, w: .09, h: .16 },
        { id: 'U', label: 'U', x: .10, y: .02, w: .07, h: .10 },
        { id: 'Tab', label: 'TAB', x: .19, y: .02, w: .08, h: .10 },
        { id: 'T', label: 'T', x: .29, y: .02, w: .07, h: .10 },
        { id: 'L', label: 'L', x: .38, y: .02, w: .07, h: .10 },
        { id: 'M', label: 'M', x: .47, y: .02, w: .07, h: .10 },
        { id: 'Edit', label: 'EDIT', x: .91, y: .01, w: .08, h: .06 },
        { id: 'Save', label: 'SAVE', x: .71, y: .01, w: .09, h: .06 },
        { id: 'Reset', label: 'RESET', x: .81, y: .01, w: .09, h: .06 },
        { id: 'Num1', label: '1', x: .33, y: .30, w: .055, h: .09 },
        { id: 'Num2', label: '2', x: .40, y: .30, w: .055, h: .09 },
        { id: 'Num3', label: '3', x: .47, y: .30, w: .055, h: .09 },
        { id: 'Num4', label: '4', x: .54, y: .30, w: .055, h: .09 },
        { id: 'Num5', label: '5', x: .61, y: .30, w: .055, h: .09 },
        { id: 'Num6', label: '6', x: .33, y: .41, w: .055, h: .09 },
        { id: 'Num7', label: '7', x: .40, y: .41, w: .055, h: .09 },
        { id: 'Num8', label: '8', x: .47, y: .41, w: .055, h: .09 },
        { id: 'Mouse1', label: 'LMB', x: .70, y: .48, w: .09, h: .16 },
        { id: 'Mouse2', label: 'RMB', x: .70, y: .27, w: .09, h: .16 }
    ];
    controls.forEach(function (control) {
        control.panel = $.CreatePanel('Panel', root, 'Touch' + control.id);
        control.panel.AddClass('touch-control');
        control.panel.hittest = false;
        control.panel.style.backgroundColor = '#254b4188';
        if (control.id === 'Edit' || control.id === 'Save' || control.id === 'Reset')
            control.panel.style.zIndex = '10';
        control.labelPanel = $.CreatePanel('Label', control.panel, '');
        control.labelPanel.text = control.label;
        control.labelPanel.AddClass('touch-control-label');
        control.labelPanel.hittest = false;
    });
    var lastLayout, lastSizes, lastEditing;
    function update() {
        if (!root || !root.IsValid()) return;
        var layout = GameInterfaceAPI.GetSettingString('cl_touch_layout') || '';
        var sizes = GameInterfaceAPI.GetSettingString('cl_touch_sizes') || '';
        var reset = Number(GameInterfaceAPI.GetSettingString('cl_touch_reset')) === 1;
        var editing = Number(GameInterfaceAPI.GetSettingString('cl_touch_edit_mode')) === 1;
        if (layout !== lastLayout || sizes !== lastSizes || editing !== lastEditing || reset) {
            var pairs = layout.trim().split(/\s+/), sizePairs = sizes.trim().split(/\s+/);
            var validPrefix = !!layout, validSizes = !!sizes;
            controls.forEach(function (control, i) {
                var x = Number(pairs[i * 2]), y = Number(pairs[i * 2 + 1]);
                validPrefix = validPrefix && isFinite(x) && isFinite(y) && x >= 0 && x <= 1 && y >= 0 && y <= 1;
                if (!validPrefix || reset) { x = control.x; y = control.y; }
                var w = Number(sizePairs[i * 2]), h = Number(sizePairs[i * 2 + 1]);
                validSizes = validSizes && isFinite(w) && isFinite(h) && w >= .04 && h >= .04 && w <= 1 && h <= 1;
                if (!validSizes || reset) { w = control.w; h = control.h; }
                x = Math.min(x, 1 - w); y = Math.min(y, 1 - h);
                control.panel.style.width = (w * 100) + '%';
                control.panel.style.height = (h * 100) + '%';
                control.panel.style.position = (x * 100) + '% ' + (y * 100) + '% 0px';
                control.panel.visible = editing || (control.id !== 'Save' && control.id !== 'Reset');
                control.panel.style.backgroundColor = editing ? '#75651acc' : '#254b4188';
                if (control.id === 'Edit') control.labelPanel.text = editing ? 'CANCEL' : 'EDIT';
            });
            lastLayout = layout; lastSizes = sizes; lastEditing = editing;
        }
        $.Schedule(.05, update);
    }
    update();
})();
