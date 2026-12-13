#pragma once

#include <Windows.h>

#include <algorithm>

#include "Collision.h"
#include "Math.h"
#include "Window.h"

// ---------------------------------------------------------------------------
// First person player
//
// WASD moves, the mouse looks, shift runs and space jumps. The player is a box
// standing on the terrain; every move is tested against the
// collision world one axis at a time, so walls stop the player but still let
// them slide along.
// ---------------------------------------------------------------------------
class Player
{
public:
	void init(const Vec3& startPosition, float startYaw = 0.0f)
	{
		position = startPosition;
		yaw = startYaw;
		pitch = 0.0f;
		velocity = Vec3(0, 0, 0);
		onGround = false;
		mouseInitialised = false;
	}

	void update(Window& win, float dt, const CollisionWorld& world)
	{
		// a slow frame (loading, a break point) should not teleport the player
		dt = std::min(dt, 0.1f);

		updateLook(win);
		updateMovement(win, dt, world);
	}

	// --- camera -------------------------------------------------------

	Vec3 eyePosition() const
	{
		return position + Vec3(0.0f, eyeHeight, 0.0f);
	}

	Vec3 forward() const
	{
		const float cosPitch = cosf(pitch);
		return Vec3(cosPitch * sinf(yaw), sinf(pitch), cosPitch * cosf(yaw));
	}

	Matrix viewMatrix() const
	{
		return Matrix::LookAt(eyePosition(), eyePosition() + forward(), Vec3(0, 1, 0));
	}

	// The player's box (feet at position, so the centre is half a box higher)
	AABB bounds() const
	{
		return AABB::fromCentreAndHalfExtents(position + Vec3(0.0f, halfExtents.y, 0.0f), halfExtents);
	}

	const Vec3& getPosition() const { return position; }

	// Height of the ground under the player, kept up to date by the scene
	void setGroundHeight(float height) { groundHeight = height; }
	bool isOnGround() const { return onGround; }

private:
	// Mouse look. The cursor is pulled back to the middle of the window every
	// frame, so the look direction keeps changing even when the mouse reaches
	// the edge of the screen.
	void updateLook(Window& win)
	{
		if (GetForegroundWindow() != win.hwnd)
		{
			mouseInitialised = false;
			return;
		}

		const int centreX = win.width / 2;
		const int centreY = win.height / 2;

		if (mouseInitialised == false)
		{
			mouseInitialised = true;
			win.mousex = centreX;
			win.mousey = centreY;
			return;
		}

		float deltaX = (float)(win.mousex - centreX);
		float deltaY = (float)(win.mousey - centreY);

		// A message that carries its own mouse position (a click, for example)
		// can report a coordinate far from the centre. Clamping keeps one odd
		// message from spinning the camera round.
		deltaX = std::min(std::max(deltaX, -maxMouseDelta), maxMouseDelta);
		deltaY = std::min(std::max(deltaY, -maxMouseDelta), maxMouseDelta);

		yaw += deltaX * mouseSensitivity;
		pitch -= deltaY * mouseSensitivity;

		// stop the camera from tipping over
		pitch = std::min(std::max(pitch, -1.5f), 1.5f);

		POINT centre = { centreX, centreY };
		ClientToScreen(win.hwnd, &centre);
		SetCursorPos(centre.x, centre.y);

		win.mousex = centreX;
		win.mousey = centreY;
	}

	void updateMovement(Window& win, float dt, const CollisionWorld& world)
	{
		// movement relative to where the player is looking, but never flying
		const Vec3 flatForward(sinf(yaw), 0.0f, cosf(yaw));
		const Vec3 flatRight(cosf(yaw), 0.0f, -sinf(yaw));

		Vec3 wish(0, 0, 0);

		if (win.keys['W'])
			wish = wish + flatForward;

		if (win.keys['S'])
			wish = wish - flatForward;

		if (win.keys['D'])
			wish = wish + flatRight;

		if (win.keys['A'])
			wish = wish - flatRight;

		const bool running = win.keys[VK_SHIFT] || win.keys[VK_LSHIFT] || win.keys[VK_RSHIFT];
		const float speed = running ? runSpeed : walkSpeed;

		Vec3 horizontal(0, 0, 0);

		if (wish.LengthSquare() > 0.0f)
		{
			horizontal = wish.normalize() * speed;
		}

		velocity.x = horizontal.x;
		velocity.z = horizontal.z;

		// jump and gravity
		if (win.keys[VK_SPACE] && onGround)
		{
			velocity.y = jumpSpeed;
			onGround = false;
		}

		velocity.y -= gravity * dt;

		const Vec3 movement = velocity * dt;

		// move one axis at a time so the player slides along walls
		onGround = false;

		moveAxis(movement, 0, world);	// x
		moveAxis(movement, 2, world);	// z
		moveAxis(movement, 1, world);	// y

		// the ground follows the terrain under the player
		if (position.y <= groundHeight)
		{
			position.y = groundHeight;
			velocity.y = 0.0f;
			onGround = true;
		}
	}

	// Move along one axis, and undo the move if it puts the player inside
	// something
	void moveAxis(const Vec3& movement, int axis, const CollisionWorld& world)
	{
		float& value = (axis == 0) ? position.x : (axis == 1) ? position.y : position.z;
		const float amount = (axis == 0) ? movement.x : (axis == 1) ? movement.y : movement.z;

		if (amount == 0.0f)
			return;

		value += amount;

		if (world.collides(bounds()) == false)
			return;

		value -= amount;

		if (axis == 1)
		{
			if (amount < 0.0f)
				onGround = true;	// landed on top of something

			velocity.y = 0.0f;
		}
	}

	// Where the player is (feet position)
	Vec3 position = Vec3(0, 0, -10);
	Vec3 velocity = Vec3(0, 0, 0);

	float yaw = 0.0f;
	float pitch = 0.0f;

	float eyeHeight = 1.7f;
	Vec3 halfExtents = Vec3(0.35f, 0.9f, 0.35f);
	bool onGround = false;
	float groundHeight = 0.0f;
	bool mouseInitialised = false;

	float mouseSensitivity = 0.0022f;
	float maxMouseDelta = 100.0f;		// pixels of look per frame, at most
	float walkSpeed = 4.0f;
	float runSpeed = 8.0f;
	float jumpSpeed = 5.0f;
	float gravity = 14.0f;
};
