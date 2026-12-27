/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which classes are in the list of the game's own, that an object is read back as
// OleLoadFromStream reads it when its class is in the list and never created when it is not, and
// that asking for a locomotor always gives one. The classes registered here are stand-ins, and no
// game data is read.

#include "classlist.h"

#include <cstdio>
#include <initializer_list>

namespace {

CLSID const ID_Plain = {0x5CDB4F0E, 0xC61A, 0x42D4, {0x9A, 0x1F, 0xD1, 0x87, 0xEC, 0x1B, 0x5C, 0x01}};
CLSID const ID_Other = {0x5CDB4F0E, 0xC61A, 0x42D4, {0x9A, 0x1F, 0xD1, 0x87, 0xEC, 0x1B, 0x5C, 0x02}};
CLSID const ID_Locomotor = {0x5CDB4F0E, 0xC61A, 0x42D4, {0x9A, 0x1F, 0xD1, 0x87, 0xEC, 0x1B, 0x5C, 0x03}};
CLSID const ID_Failing = {0x5CDB4F0E, 0xC61A, 0x42D4, {0x9A, 0x1F, 0xD1, 0x87, 0xEC, 0x1B, 0x5C, 0x04}};
CLSID const ID_Unlisted = {0x5CDB4F0E, 0xC61A, 0x42D4, {0x9A, 0x1F, 0xD1, 0x87, 0xEC, 0x1B, 0x5C, 0x05}};
CLSID const ID_Unknown = {0x5CDB4F0E, 0xC61A, 0x42D4, {0x9A, 0x1F, 0xD1, 0x87, 0xEC, 0x1B, 0x5C, 0x06}};

int Failures = 0;
int Created = 0;
int Alive = 0;


void Check(bool condition, char const * what)
{
	if (!condition) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


/*
 * An object that saves one number and, while the number is not zero, a locomotor it carries. A
 * stand-in locomotor answers for ILocomotion, of which only the IUnknown part is called here.
 */
class StandInClass : public IPersistStream
{
	public:
		explicit StandInClass(CLSID const & id) : ID(id), References(0), Value(0), Carried(NULL) {Created++; Alive++;}
		virtual ~StandInClass(void) {if (Carried != NULL) Carried->Release(); Alive--;}

		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void ** object) override
		{
			bool const locomotor = (ID == ID_Locomotor || ID == CLSID_TeleportLocomotion);
			if (riid != IID_IUnknown && riid != IID_IPersist && riid != IID_IPersistStream && !(locomotor && riid == IID_ILocomotion)) {
				*object = NULL;
				return(E_NOINTERFACE);
			}
			*object = this;
			AddRef();
			return(S_OK);
		}

		ULONG STDMETHODCALLTYPE AddRef(void) override {return(++References);}

		ULONG STDMETHODCALLTYPE Release(void) override
		{
			ULONG const left = --References;
			if (left == 0) {
				delete this;
			}
			return(left);
		}

		HRESULT STDMETHODCALLTYPE GetClassID(CLSID * id) override {*id = ID; return(S_OK);}
		HRESULT STDMETHODCALLTYPE IsDirty(void) override {return(S_OK);}
		HRESULT STDMETHODCALLTYPE GetSizeMax(ULARGE_INTEGER *) override {return(E_NOTIMPL);}

		HRESULT STDMETHODCALLTYPE Load(IStream * stream) override
		{
			ULONG count = 0;
			HRESULT result = stream->Read(&Value, sizeof(Value), &count);
			if (FAILED(result) || count != sizeof(Value) || ID == ID_Failing) {
				return(E_FAIL);
			}
			return(Value != 0 ? Load_Object(stream, IID_ILocomotion, (LPVOID *)&Carried) : S_OK);
		}

		HRESULT STDMETHODCALLTYPE Save(IStream * stream, BOOL) override
		{
			return(stream->Write(&Value, sizeof(Value), NULL));
		}

		CLSID ID;
		ULONG References;
		int Value;
		IUnknown * Carried;
};


class StandInFactoryClass : public IClassFactory
{
	public:
		explicit StandInFactoryClass(CLSID const & id) : ID(id), Cookie(0) {CoRegisterClassObject(id, this, CLSCTX_INPROC_SERVER, REGCLS_MULTIPLEUSE, &Cookie);}

		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void ** object) override
		{
			*object = (riid == IID_IUnknown || riid == IID_IClassFactory) ? this : NULL;
			return(*object != NULL ? S_OK : E_NOINTERFACE);
		}

		ULONG STDMETHODCALLTYPE AddRef(void) override {return(1);}
		ULONG STDMETHODCALLTYPE Release(void) override {return(1);}
		HRESULT STDMETHODCALLTYPE LockServer(BOOL) override {return(S_OK);}

		HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown *, REFIID riid, void ** object) override
		{
			StandInClass * standin = new StandInClass(ID);
			HRESULT const result = standin->QueryInterface(riid, object);
			if (FAILED(result)) {
				delete standin;
			}
			return(result);
		}

		CLSID ID;
		DWORD Cookie;
};


struct OutcomeType {
	HRESULT Result;
	bool HasObject;
	ULONG References;
	ULONGLONG Position;
	int Created;
	int Alive;

	bool operator==(OutcomeType const &) const = default;
};


/*
 * Writes the class identifier, the number of locomotors that are to follow and those locomotors,
 * reads the object back, and releases it. A length cuts the record short.
 */
template<typename LOADER>
OutcomeType Read_Back(LOADER loader, CLSID const & id, int carried = 0, ULONG length = ~0u)
{
	IStreamPtr stream;
	CreateStreamOnHGlobal(NULL, TRUE, &stream);
	WriteClassStm(stream, id);
	for (int left = carried; left >= 0; left--) {
		stream->Write(&left, sizeof(left), NULL);
		if (left > 0) {
			WriteClassStm(stream, ID_Locomotor);
		}
	}
	if (length != ~0u) {
		ULARGE_INTEGER size;
		size.QuadPart = length;
		stream->SetSize(size);
	}
	LARGE_INTEGER const start = {};
	stream->Seek(start, STREAM_SEEK_SET, NULL);

	int const created = Created;
	int const alive = Alive;
	LPVOID object = &Failures;
	OutcomeType outcome = {};
	outcome.Result = loader(stream, &object);
	outcome.HasObject = (object != NULL);
	outcome.Created = Created - created;
	outcome.Alive = Alive - alive;
	ULARGE_INTEGER position = {};
	stream->Seek(start, STREAM_SEEK_CUR, &position);
	outcome.Position = position.QuadPart;
	if (SUCCEEDED(outcome.Result) && object != NULL) {
		StandInClass * standin = (StandInClass *)object;
		outcome.References = standin->References;
		standin->Release();
	}
	Check(Alive == alive, "nothing outlives its last reference");
	return(outcome);
}


bool Refused(OutcomeType const & outcome, HRESULT result)
{
	return(outcome.Result == result && !outcome.HasObject && outcome.Created == 0 && outcome.Position == sizeof(CLSID));
}


void Test_List(void)
{
	Check(!ClassList::Contains(ID_Plain) && !ClassList::Contains(CLSID_NULL), "the list starts empty");

	ClassList::Add(ID_Plain, false);
	ClassList::Add(ID_Locomotor, true);
	Check(ClassList::Contains(ID_Plain) && ClassList::Contains(ID_Locomotor), "a class added is in the list");
	Check(!ClassList::Contains(ID_Unknown), "an unknown class is not");
	Check(!ClassList::Contains(CLSID_NULL), "the empty identifier is not");
	Check(ClassList::Contains_Locomotor(ID_Locomotor), "a locomotor is known as one");
	Check(!ClassList::Contains_Locomotor(ID_Plain), "another class is no locomotor");
	Check(!ClassList::Contains_Locomotor(ID_Unknown) && !ClassList::Contains_Locomotor(CLSID_NULL), "nor is an identifier outside the list");

	ClassList::Clear();
	Check(!ClassList::Contains(ID_Plain) && !ClassList::Contains_Locomotor(ID_Locomotor), "nothing is left after a clear");
}


void Test_Load(void)
{
	auto const own = [](IStream * stream, LPVOID * object) {return(Load_Object(stream, IID_IUnknown, object));};
	auto const ole = [](IStream * stream, LPVOID * object) {return(OleLoadFromStream(stream, IID_IUnknown, object));};
	auto const own_loco = [](IStream * stream, LPVOID * object) {return(Load_Object(stream, IID_ILocomotion, object));};
	auto const ole_loco = [](IStream * stream, LPVOID * object) {return(OleLoadFromStream(stream, IID_ILocomotion, object));};

	OutcomeType const plain = Read_Back(own, ID_Plain);
	Check(plain.Result == S_OK && plain.HasObject && plain.References == 1, "a listed object comes back with one reference");
	Check(plain == Read_Back(ole, ID_Plain), "a listed object is read as OleLoadFromStream reads it");
	Check(Read_Back(own_loco, ID_Locomotor) == Read_Back(ole_loco, ID_Locomotor), "so is a locomotor");
	Check(Read_Back(own_loco, ID_Locomotor, 3) == Read_Back(ole_loco, ID_Locomotor, 3), "so is one that carries others");
	Check(Read_Back(own, ID_Failing) == Read_Back(ole, ID_Failing), "a failed load gives the same result");
	Check(Read_Back(own, ID_Plain, 0, 0) == Read_Back(ole, ID_Plain, 0, 0), "so does an empty stream");
	Check(Read_Back(own, ID_Plain, 0, 8) == Read_Back(ole, ID_Plain, 0, 8), "so does a stream that ends inside the identifier");
	Check(Read_Back(own, ID_Plain, 0, sizeof(CLSID)) == Read_Back(ole, ID_Plain, 0, sizeof(CLSID)), "so does one that ends after it");
	Check(Read_Back(own, CLSID_NULL) == Read_Back(ole, CLSID_NULL), "so does the empty identifier");
	Check(Read_Back(own, ID_Unknown) == Read_Back(ole, ID_Unknown), "so does an unknown class");

	Check(Refused(Read_Back(own, CLSID_NULL), REGDB_E_CLASSNOTREG), "the empty identifier creates nothing");
	Check(Refused(Read_Back(own, ID_Unlisted), REGDB_E_CLASSNOTREG), "a class outside the list is not created");
	Check(Refused(Read_Back(own_loco, ID_Plain), E_NOINTERFACE), "a class that is no locomotor is not created as one");
	Check(Refused(Read_Back([](IStream * stream, LPVOID * object) {return(Load_Object(stream, IID_IUnknown, object, ID_Other));}, ID_Plain), E_NOINTERFACE),
		"another class than the one expected is not created");
	Check(Read_Back([](IStream * stream, LPVOID * object) {return(Load_Object(stream, IID_IUnknown, object, ID_Plain));}, ID_Plain) == plain,
		"the class expected is read as before");

	Check(Read_Back(own_loco, ID_Locomotor, 15).Result == S_OK, "sixteen locomotors may be nested");
	OutcomeType const deep = Read_Back(own_loco, ID_Locomotor, 16);
	Check(FAILED(deep.Result) && !deep.HasObject && deep.Alive == 0, "a seventeenth ends the load");
	Check(Read_Back(own_loco, ID_Locomotor, 15).Result == S_OK, "the next load starts from the top again");
}


void Test_Create(void)
{
	int const alive = Alive;
	for (CLSID const & id : {ID_Locomotor, ID_Plain, ID_Unlisted, ID_Unknown, CLSID_NULL}) {
		ILocomotionPtr locomotor = Create_Locomotor(id);
		StandInClass * standin = (StandInClass *)(LPVOID)locomotor.GetInterfacePtr();
		Check(standin != NULL && standin->References == 1, "a locomotor is always created, with one reference");
		Check(standin != NULL && standin->ID == (id == ID_Locomotor ? ID_Locomotor : CLSID_TeleportLocomotion), "it is the one named, or the default");
	}
	Check(Alive == alive, "it goes with its pointer");
}

}	// namespace


int main(void)
{
	Test_List();

	if (FAILED(CoInitialize(NULL))) {
		std::printf("FAILED: COM did not start\n");
		return(1);
	}
	{
		StandInFactoryClass factories[] = {
			StandInFactoryClass(ID_Plain), StandInFactoryClass(ID_Other), StandInFactoryClass(ID_Locomotor),
			StandInFactoryClass(ID_Failing), StandInFactoryClass(ID_Unlisted), StandInFactoryClass(CLSID_TeleportLocomotion),
		};
		for (StandInFactoryClass const & factory : factories) {
			if (factory.ID != ID_Unlisted) {
				ClassList::Add(factory.ID, factory.ID == ID_Locomotor || factory.ID == CLSID_TeleportLocomotion);
			}
		}

		Test_Load();
		Test_Create();

		for (StandInFactoryClass const & factory : factories) {
			CoRevokeClassObject(factory.Cookie);
		}
	}
	CoUninitialize();

	if (Failures == 0) {
		std::printf("classlist: all checks passed\n");
	}
	return(Failures == 0 ? 0 : 1);
}
