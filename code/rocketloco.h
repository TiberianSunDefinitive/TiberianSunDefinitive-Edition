#pragma once

#include "loco.h"
#include "rocketlogic.h"

class CRCEngine;

class RocketLocomotionClass : public LocomotionClass
{
		typedef LocomotionClass BASECLASS;

	public:
		RocketLocomotionClass(void);
		virtual ~RocketLocomotionClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual boolean STDMETHODCALLTYPE Is_Moving(void) override;
		virtual Coord STDMETHODCALLTYPE Destination(void) override;
		virtual Coord STDMETHODCALLTYPE Head_To_Coord(void) override;
		virtual MoveType STDMETHODCALLTYPE Can_Enter_Cell(Cell cell) override;
		virtual Matrix3D STDMETHODCALLTYPE Draw_Matrix(int * key) override;
		virtual boolean STDMETHODCALLTYPE Process(void) override;
		virtual void STDMETHODCALLTYPE Move_To(Coord to) override;
		virtual void STDMETHODCALLTYPE Stop_Moving(void) override;
		virtual void STDMETHODCALLTYPE Do_Turn(DirType dir) override;
		virtual void STDMETHODCALLTYPE Force_Immediate_Destination(Coord coord) override;
		virtual LayerType STDMETHODCALLTYPE In_Which_Layer(void) override;
		virtual boolean STDMETHODCALLTYPE Is_Moving_Now(void) override;
		virtual int STDMETHODCALLTYPE Apparent_Speed(void) override;
		virtual FireErrorType STDMETHODCALLTYPE Can_Fire(void) override;
		virtual boolean STDMETHODCALLTYPE Is_Ion_Sensitive(void) override;

		void Set_Elite_Launcher(bool elite) { IsEliteLauncher = elite; }
		void Update_Target_Coord(Coord const & coord);
		void Compute_CRC(CRCEngine & crc) const;

	private:
		void Detonate(RocketLogic::RocketTypeEntry const & cfg);

		Coord DestinationCoord;
		bool IsMoving;
		bool IsEliteLauncher;
		RocketLogic::FlightState State;
};
