// The game's end of the relay: a port of this PC that speaks CnCNet's version 3 relay protocol. Each datagram begins
// with the 32-bit IDs of its sender and its receiver. No Winsock type appears here, as the header goes with <windows.h>.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

class BridgeClass
{
	public:
		static constexpr std::size_t HEADER = 8;
		static constexpr std::uint32_t EVERYONE = 0xffffffff;	// As the receiver, all others in the room.

		BridgeClass(void) = default;
		~BridgeClass(void) {Close();}
		BridgeClass(BridgeClass const &) = delete;
		BridgeClass & operator=(BridgeClass const &) = delete;

		bool Open(void);
		void Close(void);
		int Port(void) const {return(Number);}

		static std::uint32_t Sender(std::span<std::uint8_t const> datagram);
		static std::uint32_t Receiver(std::span<std::uint8_t const> datagram);
		static void Set_Receiver(std::span<std::uint8_t> datagram, std::uint32_t id);

		// The size of the next datagram for the other players, or 0 when none is waiting.
		std::size_t Take(std::span<std::uint8_t> buffer);
		void Deliver(std::span<std::uint8_t const> datagram);

		// The match runs in another process, and the bridge is needed for as long as that one runs.
		bool Follow(unsigned long process);
		bool Following(void) const {return(Match != nullptr);}
		bool Match_Over(void) const;

	private:
		struct SeatType
		{
			std::uint32_t Id = 0;
			std::uint16_t Port = 0;
		};

		SeatType * Seat(std::uint32_t id);

		std::uintptr_t Socket = ~std::uintptr_t{};
		int Number = 0;
		void * Match = nullptr;
		std::array<SeatType, 4> Seats;	// The lobby's and the match's IDs on this PC, with room to spare.
};
