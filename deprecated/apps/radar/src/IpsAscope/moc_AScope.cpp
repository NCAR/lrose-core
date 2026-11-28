/****************************************************************************
** Meta object code from reading C++ file 'AScope.hh'
**
** Created by: The Qt Meta Object Compiler version 69 (Qt 6.10.3)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include "AScope.hh"
#include <QtGui/qtextcursor.h>
#include <QtCore/qmetatype.h>

#include <QtCore/qtmochelpers.h>

#include <memory>


#include <QtCore/qxptype_traits.h>
#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'AScope.hh' doesn't include <QObject>."
#elif Q_MOC_OUTPUT_REVISION != 69
#error "This file was generated using the moc from 6.10.3. It"
#error "cannot be used with the include files from this version of Qt."
#error "(The moc has changed too much.)"
#endif

#ifndef Q_CONSTINIT
#define Q_CONSTINIT
#endif

QT_WARNING_PUSH
QT_WARNING_DISABLE_DEPRECATED
QT_WARNING_DISABLE_GCC("-Wuseless-cast")
namespace {
struct qt_meta_tag_ZN6AScopeE_t {};
} // unnamed namespace

template <> constexpr inline auto AScope::qt_create_metaobjectdata<qt_meta_tag_ZN6AScopeE_t>()
{
    namespace QMC = QtMocConstants;
    QtMocHelpers::StringRefStorage qt_stringData {
        "AScope",
        "returnTSItem",
        "",
        "AScope::TimeSeries",
        "pItem",
        "newTSItemSlot",
        "plotTypeSlot",
        "plotType",
        "plotTypeChange",
        "PlotInfo*",
        "pi",
        "TS_PLOT_TYPES",
        "tabChangeSlot",
        "index",
        "gainChangeSlot",
        "upSlot",
        "dnSlot",
        "autoScaleSlot",
        "saveImageSlot",
        "pauseSlot",
        "p",
        "channelSlot",
        "c",
        "setGateNumber",
        "val",
        "blockSizeSlot",
        "size",
        "windowSlot",
        "alongBeamSlot",
        "getBlockSize",
        "getChannel"
    };

    QtMocHelpers::UintData qt_methods {
        // Signal 'returnTSItem'
        QtMocHelpers::SignalData<void(AScope::TimeSeries)>(1, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 3, 4 },
        }}),
        // Slot 'newTSItemSlot'
        QtMocHelpers::SlotData<void(AScope::TimeSeries)>(5, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 3, 4 },
        }}),
        // Slot 'plotTypeSlot'
        QtMocHelpers::SlotData<void(int)>(6, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Int, 7 },
        }}),
        // Slot 'plotTypeChange'
        QtMocHelpers::SlotData<void(PlotInfo *, enum TS_PLOT_TYPES)>(8, 2, QMC::AccessPublic, QMetaType::Void, {{
            { 0x80000000 | 9, 10 }, { 0x80000000 | 11, 7 },
        }}),
        // Slot 'tabChangeSlot'
        QtMocHelpers::SlotData<void(int)>(12, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Int, 13 },
        }}),
        // Slot 'gainChangeSlot'
        QtMocHelpers::SlotData<void(double)>(14, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Double, 2 },
        }}),
        // Slot 'upSlot'
        QtMocHelpers::SlotData<void()>(15, 2, QMC::AccessPublic, QMetaType::Void),
        // Slot 'dnSlot'
        QtMocHelpers::SlotData<void()>(16, 2, QMC::AccessPublic, QMetaType::Void),
        // Slot 'autoScaleSlot'
        QtMocHelpers::SlotData<void()>(17, 2, QMC::AccessPublic, QMetaType::Void),
        // Slot 'saveImageSlot'
        QtMocHelpers::SlotData<void()>(18, 2, QMC::AccessPublic, QMetaType::Void),
        // Slot 'pauseSlot'
        QtMocHelpers::SlotData<void(bool)>(19, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Bool, 20 },
        }}),
        // Slot 'channelSlot'
        QtMocHelpers::SlotData<void(int)>(21, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Int, 22 },
        }}),
        // Slot 'setGateNumber'
        QtMocHelpers::SlotData<void()>(23, 2, QMC::AccessPublic, QMetaType::Void),
        // Slot 'setGateNumber'
        QtMocHelpers::SlotData<void(int)>(23, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Int, 24 },
        }}),
        // Slot 'blockSizeSlot'
        QtMocHelpers::SlotData<void(int)>(25, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Int, 26 },
        }}),
        // Slot 'windowSlot'
        QtMocHelpers::SlotData<void(bool)>(27, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Bool, 2 },
        }}),
        // Slot 'alongBeamSlot'
        QtMocHelpers::SlotData<void(bool)>(28, 2, QMC::AccessPublic, QMetaType::Void, {{
            { QMetaType::Bool, 2 },
        }}),
        // Slot 'getBlockSize'
        QtMocHelpers::SlotData<unsigned int() const>(29, 2, QMC::AccessPublic, QMetaType::UInt),
        // Slot 'getChannel'
        QtMocHelpers::SlotData<int() const>(30, 2, QMC::AccessPublic, QMetaType::Int),
    };
    QtMocHelpers::UintData qt_properties {
    };
    QtMocHelpers::UintData qt_enums {
    };
    return QtMocHelpers::metaObjectData<AScope, qt_meta_tag_ZN6AScopeE_t>(QMC::MetaObjectFlag{}, qt_stringData,
            qt_methods, qt_properties, qt_enums);
}
Q_CONSTINIT const QMetaObject AScope::staticMetaObject = { {
    QMetaObject::SuperData::link<QWidget::staticMetaObject>(),
    qt_staticMetaObjectStaticContent<qt_meta_tag_ZN6AScopeE_t>.stringdata,
    qt_staticMetaObjectStaticContent<qt_meta_tag_ZN6AScopeE_t>.data,
    qt_static_metacall,
    nullptr,
    qt_staticMetaObjectRelocatingContent<qt_meta_tag_ZN6AScopeE_t>.metaTypes,
    nullptr
} };

void AScope::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a)
{
    auto *_t = static_cast<AScope *>(_o);
    if (_c == QMetaObject::InvokeMetaMethod) {
        switch (_id) {
        case 0: _t->returnTSItem((*reinterpret_cast<std::add_pointer_t<AScope::TimeSeries>>(_a[1]))); break;
        case 1: _t->newTSItemSlot((*reinterpret_cast<std::add_pointer_t<AScope::TimeSeries>>(_a[1]))); break;
        case 2: _t->plotTypeSlot((*reinterpret_cast<std::add_pointer_t<int>>(_a[1]))); break;
        case 3: _t->plotTypeChange((*reinterpret_cast<std::add_pointer_t<PlotInfo*>>(_a[1])),(*reinterpret_cast<std::add_pointer_t<enum TS_PLOT_TYPES>>(_a[2]))); break;
        case 4: _t->tabChangeSlot((*reinterpret_cast<std::add_pointer_t<int>>(_a[1]))); break;
        case 5: _t->gainChangeSlot((*reinterpret_cast<std::add_pointer_t<double>>(_a[1]))); break;
        case 6: _t->upSlot(); break;
        case 7: _t->dnSlot(); break;
        case 8: _t->autoScaleSlot(); break;
        case 9: _t->saveImageSlot(); break;
        case 10: _t->pauseSlot((*reinterpret_cast<std::add_pointer_t<bool>>(_a[1]))); break;
        case 11: _t->channelSlot((*reinterpret_cast<std::add_pointer_t<int>>(_a[1]))); break;
        case 12: _t->setGateNumber(); break;
        case 13: _t->setGateNumber((*reinterpret_cast<std::add_pointer_t<int>>(_a[1]))); break;
        case 14: _t->blockSizeSlot((*reinterpret_cast<std::add_pointer_t<int>>(_a[1]))); break;
        case 15: _t->windowSlot((*reinterpret_cast<std::add_pointer_t<bool>>(_a[1]))); break;
        case 16: _t->alongBeamSlot((*reinterpret_cast<std::add_pointer_t<bool>>(_a[1]))); break;
        case 17: { uint _r = _t->getBlockSize();
            if (_a[0]) *reinterpret_cast<uint*>(_a[0]) = std::move(_r); }  break;
        case 18: { int _r = _t->getChannel();
            if (_a[0]) *reinterpret_cast<int*>(_a[0]) = std::move(_r); }  break;
        default: ;
        }
    }
    if (_c == QMetaObject::IndexOfMethod) {
        if (QtMocHelpers::indexOfMethod<void (AScope::*)(AScope::TimeSeries )>(_a, &AScope::returnTSItem, 0))
            return;
    }
}

const QMetaObject *AScope::metaObject() const
{
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject() : &staticMetaObject;
}

void *AScope::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_staticMetaObjectStaticContent<qt_meta_tag_ZN6AScopeE_t>.strings))
        return static_cast<void*>(this);
    return QWidget::qt_metacast(_clname);
}

int AScope::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QWidget::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 19)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 19;
    }
    if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 19)
            *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType();
        _id -= 19;
    }
    return _id;
}

// SIGNAL 0
void AScope::returnTSItem(AScope::TimeSeries _t1)
{
    QMetaObject::activate<void>(this, &staticMetaObject, 0, nullptr, _t1);
}
QT_WARNING_POP
