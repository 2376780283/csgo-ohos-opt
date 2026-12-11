'use strict';
(function () {
    var root = $.GetContextPanel().FindChildTraverse('TouchControls');
    if (!root) return;
    var controls = [
        { id: 'Move', label: 'MOVE', x: 0.04, y: 0.57, w: 0.28, h: 0.36, color: '#254b4188' },
        { id: 'Fire', label: 'FIRE', x: 0.81, y: 0.48, w: 0.13, h: 0.24, color: '#b6413888' },
        { id: 'Aim', label: 'ALT', x: 0.81, y: 0.24, w: 0.10, h: 0.20, color: '#566c7988' },
        { id: 'Jump', label: 'JUMP', x: 0.57, y: 0.78, w: 0.10, h: 0.18 },
        { id: 'Use', label: 'USE', x: 0.40, y: 0.08, w: 0.09, h: 0.17 },
        { id: 'Reload', label: 'R', x: 0.62, y: 0.08, w: 0.09, h: 0.17 },
        { id: 'Buy', label: 'B', x: 0.84, y: 0.08, w: 0.09, h: 0.17, color: '#60744188' }
    ];
    function place(panel, control) {
        panel.style.width = (control.w * 100) + '%';
        panel.style.height = (control.h * 100) + '%';
        panel.style.position = (control.x * 100) + '% ' + (control.y * 100) + '% 0px';
    }
    controls.forEach(function (control) {
        var panel = $.CreatePanel('Panel', root, 'Touch' + control.id);
        panel.AddClass('touch-control');
        panel.hittest = false;
        panel.style.backgroundColor = control.color || '#111a';
        var label = $.CreatePanel('Label', panel, '');
        label.text = control.label;
        label.AddClass('touch-control-label');
        label.hittest = false;
        place(panel, control);
    });
})();
