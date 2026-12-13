(() => {
    const el = id => document.getElementById(id);
    const button = el('flagForReview'), dialog = el('reviewDialog'), note = el('reviewMessage');
    const clearButton = el('clearReviewFlags');
    const status = el('reviewStatus'), errorLine = el('reviewError');
    const saveButton = el('saveReview'), cancelButton = el('cancelReview');
    let snapshot, busy = false, clearing = false;

    function selectionCount() {
        if (window.roomTileEditor?.active) return window.roomTileEditor.busy ? 0 : window.roomTileEditor.selection().length;
        if (!worldActive) return gridReviewSelection.size;
        return el('worldChoice').value === worldName ? worldSelection.size : 0;
    }

    window.updateReviewSelection = () => {
        const count = selectionCount();
        button.disabled = !meta?.profile_path || !count || clearing;
        clearButton.disabled = !meta?.profile_path || clearing ||
            (window.roomTileEditor?.active && !window.roomTileEditor.heightsReady);
        const label = window.roomTileEditor?.active ? 'room placement' : worldActive ? 'map location' : 'tile';
        el('reviewSelection').textContent = !meta?.profile_path ? 'Open a profile to save review flags.' :
            `${count} ${label}${count === 1 ? '' : 's'} selected.${worldActive ? '' : ' Cmd/Ctrl-click to add or remove tiles.'}`;
    };
    window.updateReviewSelection();

    clearButton.onclick = async () => {
        const profile_path = meta?.profile_path;
        if (!profile_path || clearing || openingProfile ||
            (window.roomTileEditor?.active && !window.roomTileEditor.heightsReady)) return;
        if (!window.confirm(`Remove ALL flagged tile groups for this profile?\n\n${profile_path}\n\nThis cannot be undone. Tile metadata will not change.`)) return;
        clearing = true;
        window.updateReviewSelection();
        status.textContent = 'Clearing review flags…';
        try {
            const response = await fetch('/api/review-flags/clear', {method: 'POST',
                headers: {'Content-Type': 'application/json'}, body: JSON.stringify({profile_path, confirm: true})});
            const result = await response.json();
            if (!response.ok) throw Error(result.error);
            status.textContent = result.removed_count === 0 ? 'No review flags to clear.' :
                `Cleared ${result.removed_count} review ${result.removed_count === 1 ? 'group' : 'groups'}.`;
        } catch (error) {
            status.textContent = `Flags not cleared: ${error.message}`;
        } finally {
            clearing = false;
            window.updateReviewSelection();
        }
    };

    button.onclick = () => {
        if (!meta?.profile_path || !selectionCount() || clearing) return;
        snapshot = window.roomTileEditor?.active ?
            {source: 'room', room: window.roomTileEditor.room, locations: window.roomTileEditor.selection()} : worldActive ?
            {source: 'world_map', world: worldName, locations: [...worldSelection.values()].map(({x, y}) => ({x, y}))} :
            {source: 'tile_grid', content_ids: [...gridReviewSelection]};
        snapshot.profile_path = meta.profile_path;
        const count = selectionCount(), label = snapshot.source === 'room' ? 'room placement' : worldActive ? 'map location' : 'tile';
        const worldLabel = snapshot.world === 'light' ? 'Light World' : 'Dark World';
        el('reviewSummary').textContent = `${count} ${label}${count === 1 ? '' : 's'}${snapshot.source === 'room' ? ` in room 0x${snapshot.room.toString(16)}` : worldActive ? ` in ${worldLabel}` : ''} · ${meta.profile_path}`;
        note.value = errorLine.textContent = '';
        dialog.showModal();
    };

    cancelButton.onclick = () => dialog.close();
    dialog.oncancel = event => { if (busy) event.preventDefault(); };
    el('reviewForm').onsubmit = async event => {
        event.preventDefault();
        if (busy || !dialog.open || !snapshot) return;
        const message = note.value.trim();
        if (!message) {
            errorLine.textContent = 'Describe the issue before saving.';
            note.focus();
            return;
        }
        errorLine.textContent = '';
        busy = note.readOnly = saveButton.disabled = cancelButton.disabled = true;
        try {
            const response = await fetch('/api/review-flags', {method: 'POST',
                headers: {'Content-Type': 'application/json'}, body: JSON.stringify({...snapshot, message})});
            const result = await response.json();
            if (!response.ok) throw Error(result.error);
            status.textContent = `Flag saved · ${result.group_count} review ${result.group_count === 1 ? 'group' : 'groups'} in ${result.path}`;
            dialog.close();
        } catch (error) {
            errorLine.textContent = `Flag not saved: ${error.message}`;
        } finally {
            busy = note.readOnly = saveButton.disabled = cancelButton.disabled = false;
        }
    };
})();
