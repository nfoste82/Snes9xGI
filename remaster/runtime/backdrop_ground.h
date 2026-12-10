#ifndef S9X_REMASTER_BACKDROP_GROUND_H
#define S9X_REMASTER_BACKDROP_GROUND_H

#include "frame.h"

// A color-zero pixel has no raster owner. Use the observed BG2 grid to locate
// backdrop floors, and retain the same-cell provisional datum for legacy data.
class RemasterBackdropGroundBases
{
	static constexpr int Missing = 32768, Conflict = 32769;
	unsigned phaseX_ = 0, phaseY_ = 0, columns_ = 0;
	int worldX_ = 0, worldY_ = 0;
	bool worldVerified_ = false;
	uint16_t area_ = 0;
	std::vector<int> bases_;
	std::vector<int> authored_;
	std::vector<uint8_t> floorEvidence_;

public:
	RemasterBackdropGroundBases(const RemasterFrame &frame, bool alttp, bool locate = false,
		const std::vector<uint8_t> *flatFloors = nullptr)
	{
		if (!alttp || (frame.area.id != 320 && frame.area.id != 321) || !frame.width || !frame.height)
			return;
		const auto &bg = frame.observedBgPixels[1];
		locate |= !frame.overworldBackdropFloors.empty();
		if (bg.size() != size_t(frame.width) * frame.height ||
			(!locate && std::none_of(frame.tileInstances.begin(), frame.tileInstances.end(), [](const auto &tile) {
				return tile.source == RemasterSourceType::Background && tile.sourceIndex == 1 && tile.savedPlacementOffsetStatus >= 2;
			}))) return;
		area_ = frame.area.id;
		std::vector<const RemasterContextLocation *> locations;
		if (locate) {
			locations.resize(frame.tileInstances.size() + 1);
			for (const auto &entry : frame.contextLocations) {
				const auto id = entry.first;
				if (!id || id >= locations.size() || entry.second.area != area_ || entry.second.background != 1 ||
					entry.second.x > 8191 || entry.second.y > 8191) continue;
				locations[id] = &entry.second;
			}
		}
		bool worldConflict = false;
		for (unsigned y = 0; y < frame.height; ++y)
			for (unsigned x = 0; x < frame.width; ++x)
			{
				const auto &pixel = bg[size_t(y) * frame.width + x];
				if (!pixel.instanceId || pixel.instanceId > frame.tileInstances.size() || pixel.tilePixel >= 64) continue;
				const auto &tile = frame.tileInstances[pixel.instanceId - 1];
				if (tile.source != RemasterSourceType::Background || tile.sourceIndex != 1) continue;
				const unsigned px = ((pixel.tilePixel & 7) ^ (tile.hFlip ? 7 : 0)),
					py = ((pixel.tilePixel >> 3) ^ (tile.vFlip ? 7 : 0));
				const unsigned phaseX = (px - x) & 7, phaseY = (py - y) & 7;
				if (!columns_)
				{
					phaseX_ = phaseX; phaseY_ = phaseY;
					columns_ = (frame.width + phaseX + 7) / 8;
					bases_.assign(size_t(columns_) * ((frame.height + phaseY + 7) / 8), int{Missing});
					if (flatFloors) floorEvidence_.resize(bases_.size());
				}
				if (phaseX != phaseX_ || phaseY != phaseY_)
				{
					// An inconsistent raster cannot prove one display-space BG2 grid.
					bases_.clear();
					return;
				}
				if (locate && locations[pixel.instanceId]) {
					const auto &at = *locations[pixel.instanceId];
					const int wx = (int(at.x)*8 + int(px) - int(x)) & 65535;
					const int wy = (int(at.y)*8 + int(py) - int(y)) & 65535;
					if (worldVerified_) worldConflict |= wx != worldX_ || wy != worldY_;
					else { worldVerified_ = true; worldX_ = wx; worldY_ = wy; }
				}
				const int datum = tile.savedPlacementOffsetStatus >= 2 && !S9xRemasterInstanceGeometryUnresolved(tile)
					? tile.savedPlacementOffset : Conflict;
				const auto index = cell(x, y);
				if (flatFloors) floorEvidence_[index] |= (*flatFloors)[pixel.instanceId - 1] ? 1 : 2;
				auto &base = bases_[index];
				if (base == Missing) base = datum;
				else if (base != datum) base = Conflict;
			}
		worldVerified_ &= !worldConflict;
		if (worldVerified_ && !frame.overworldBackdropFloors.empty()) {
			authored_.assign(bases_.size(), int{Missing});
			for (unsigned y = 0; y < frame.height; y += 8 - ((y + phaseY_) & 7))
				for (unsigned x = 0; x < frame.width; x += 8 - ((x + phaseX_) & 7)) {
					RemasterContextLocation at;
					if (!location(x, y, at)) continue;
					const auto found = frame.overworldBackdropFloors.find(at);
					if (found != frame.overworldBackdropFloors.end()) authored_[cell(x, y)] = found->second;
				}
		}
	}

	bool location(unsigned x, unsigned y, RemasterContextLocation &at) const
	{
		if (!worldVerified_ || bases_.empty()) return false;
		at.area = area_; at.background = 1;
		at.x = ((worldX_ + x) & 65535) / 8;
		at.y = ((worldY_ + y) & 65535) / 8;
		return true;
	}

	bool authored(unsigned x, unsigned y) const
	{
		return !authored_.empty() && authored_[cell(x, y)] != Missing;
	}

	bool continuesFloor(unsigned x, unsigned y) const
	{
		if (bases_.empty() || floorEvidence_.empty()) return false;
		const auto index = cell(x, y);
		return floorEvidence_[index] == 1 && bases_[index] != Missing && bases_[index] != Conflict;
	}

	// Find visible backdrop in this world cell, whether or not it was authored.
	size_t visiblePixel(const RemasterFrame &frame, const RemasterContextLocation &at, bool includeScene = false) const
	{
		if (!worldVerified_ || bases_.empty() || at.area != area_ || at.background != 1) return SIZE_MAX;
		const int dx = (int(at.x)*8 - worldX_ + 8) & 65535;
		const int dy = (int(at.y)*8 - worldY_ + 8) & 65535;
		for (int y = std::max(0, dy - 8); y < std::min(int(frame.height), dy); ++y)
			for (int x = std::max(0, dx - 8); x < std::min(int(frame.width), dx); ++x) {
				const size_t i = size_t(y) * frame.width + x;
				if (S9xRemasterFrameBackdropGroundAt(frame, i) ||
					(includeScene && S9xRemasterFrameBackdropGroundAt(frame, i, true))) return i;
			}
		return SIZE_MAX;
	}

	void collectVisible(const RemasterProfile &profile, RemasterFrame &frame) const
	{
		if (!worldVerified_ || bases_.empty()) return;
		for (unsigned y = 0; y < frame.height; y += 8 - ((y + phaseY_) & 7))
			for (unsigned x = 0; x < frame.width; x += 8 - ((x + phaseX_) & 7)) {
				RemasterContextLocation at;
				location(x, y, at);
				const auto found = profile.overworldBackdropFloors.find(at);
				if (found != profile.overworldBackdropFloors.end() && visiblePixel(frame, at, true) != SIZE_MAX)
					frame.overworldBackdropFloors.insert(*found);
			}
	}

	int at(unsigned x, unsigned y) const
	{
		if (bases_.empty()) return 0;
		if (authored(x, y)) return authored_[cell(x, y)];
		const int base = bases_[cell(x, y)];
		return base == Missing || base == Conflict ? 0 : base;
	}

private:
	size_t cell(unsigned x, unsigned y) const
	{
		return size_t((y + phaseY_) / 8) * columns_ + (x + phaseX_) / 8;
	}
};

inline void S9xRemasterApplyBackdropFloors(const RemasterProfile &profile, RemasterFrame &frame)
{
	frame.overworldBackdropFloors.clear();
	if (profile.overworldBackdropFloors.empty() || profile.romSha256 != frame.profileRomSha256 ||
		frame.profileRomSha256 != "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb") return;
	const RemasterBackdropGroundBases grid(frame, true, true);
	grid.collectVisible(profile, frame);
	if (!frame.overworldBackdropFloors.empty()) frame.schemaVersion = std::max<uint32_t>(frame.schemaVersion, 46);
}

#endif
