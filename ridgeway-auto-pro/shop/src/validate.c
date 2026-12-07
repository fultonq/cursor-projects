#include "platform.h"

#include "validate.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static ShopValidation ok_result(void)
{
    ShopValidation v = {.ok = true, .message = "ok"};
    return v;
}

static ShopValidation fail_result(const char *msg)
{
    ShopValidation v = {.ok = false, .message = {0}};
    snprintf(v.message, sizeof(v.message), "%s", msg);
    return v;
}

static bool nonempty(const char *s)
{
    return s && s[0];
}

static bool looks_like_phone(const char *s)
{
    if (!nonempty(s)) {
        return true; /* optional */
    }
    int digits = 0;
    for (const char *p = s; *p; p++) {
        if (isdigit((unsigned char)*p)) {
            digits++;
        }
    }
    return digits >= 7;
}

ShopValidation shop_validate_customer(const Customer *c)
{
    if (!c) {
        return fail_result("Customer is null");
    }
    if (!nonempty(c->name) || strlen(c->name) < 2) {
        return fail_result("Customer name required (min 2 chars)");
    }
    if (!looks_like_phone(c->phone)) {
        return fail_result("Phone must contain at least 7 digits");
    }
    if (nonempty(c->email) && !strchr(c->email, '@')) {
        return fail_result("Email must contain @");
    }
    return ok_result();
}

ShopValidation shop_validate_vehicle(const Vehicle *v)
{
    if (!v) {
        return fail_result("Vehicle is null");
    }
    if (v->year < 1980 || v->year > 2100) {
        return fail_result("Year must be 1980-2100");
    }
    if (!nonempty(v->make) || !nonempty(v->model)) {
        return fail_result("Make and model required");
    }
    if (!nonempty(v->vin) || strlen(v->vin) < 5) {
        return fail_result("VIN required (min 5 chars)");
    }
    if (v->mileage < 0 || v->mileage > 2000000) {
        return fail_result("Mileage out of range");
    }
    if (v->price < 0.0 || v->price > 10000000.0) {
        return fail_result("Price out of range");
    }
    if (v->status < 0 || v->status >= VEH_STATUS_COUNT) {
        return fail_result("Invalid vehicle status");
    }
    return ok_result();
}

ShopValidation shop_validate_part(const Part *p)
{
    if (!p) {
        return fail_result("Part is null");
    }
    if (!nonempty(p->sku)) {
        return fail_result("SKU required");
    }
    if (!nonempty(p->name)) {
        return fail_result("Part name required");
    }
    if (p->qty < 0 || p->reorder_at < 0) {
        return fail_result("Qty and reorder cannot be negative");
    }
    if (p->cost < 0.0 || p->price < 0.0) {
        return fail_result("Cost/price cannot be negative");
    }
    return ok_result();
}

ShopValidation shop_validate_workorder(const ShopDB *db, const WorkOrder *w)
{
    if (!db || !w) {
        return fail_result("Work order is null");
    }
    if (!shop_find_customer((ShopDB *)db, w->customer_id)) {
        return fail_result("Customer ID not found");
    }
    if (w->vehicle_id != 0 && !shop_find_vehicle((ShopDB *)db, w->vehicle_id)) {
        return fail_result("Vehicle ID not found");
    }
    if (w->tech_id != 0) {
        Staff *s = shop_find_staff((ShopDB *)db, w->tech_id);
        if (!s || s->role != ROLE_TECH) {
            return fail_result("Tech ID must be an active technician");
        }
    }
    if (w->cs_id != 0) {
        Staff *s = shop_find_staff((ShopDB *)db, w->cs_id);
        if (!s || s->role != ROLE_CS) {
            return fail_result("CS ID must be customer service staff");
        }
    }
    if (w->status < 0 || w->status >= WO_STATUS_COUNT) {
        return fail_result("Invalid work order status");
    }
    if (!nonempty(w->description)) {
        return fail_result("Description required");
    }
    if (w->labor_hours < 0.0 || w->labor_rate < 0.0 || w->parts_total < 0.0) {
        return fail_result("Money/hours cannot be negative");
    }
    return ok_result();
}

ShopValidation shop_validate_staff(const Staff *s)
{
    if (!s) {
        return fail_result("Staff is null");
    }
    if (!nonempty(s->name) || strlen(s->name) < 2) {
        return fail_result("Staff name required");
    }
    if (s->role < 0 || s->role >= ROLE_COUNT) {
        return fail_result("Role must be 0=Tech 1=Parts 2=CS");
    }
    return ok_result();
}

ShopValidation shop_can_delete_customer(const ShopDB *db, int id)
{
    if (!shop_find_customer((ShopDB *)db, id)) {
        return fail_result("Customer not found");
    }
    for (int i = 0; i < db->workorder_count; i++) {
        if (db->workorders[i].customer_id == id &&
            db->workorders[i].status != WO_CLOSED) {
            return fail_result("Customer has open work orders");
        }
    }
    for (int i = 0; i < db->vehicle_count; i++) {
        if (db->vehicles[i].customer_id == id &&
            db->vehicles[i].status != VEH_SOLD) {
            return fail_result("Customer linked to unsold/in-shop vehicle");
        }
    }
    return ok_result();
}

ShopValidation shop_can_delete_vehicle(const ShopDB *db, int id)
{
    if (!shop_find_vehicle((ShopDB *)db, id)) {
        return fail_result("Vehicle not found");
    }
    for (int i = 0; i < db->workorder_count; i++) {
        if (db->workorders[i].vehicle_id == id &&
            db->workorders[i].status != WO_CLOSED) {
            return fail_result("Vehicle has open work orders");
        }
    }
    return ok_result();
}

ShopValidation shop_can_delete_part(const ShopDB *db, int id)
{
    if (!shop_find_part((ShopDB *)db, id)) {
        return fail_result("Part not found");
    }
    (void)id;
    return ok_result();
}

ShopValidation shop_can_delete_staff(const ShopDB *db, int id)
{
    Staff *s = shop_find_staff((ShopDB *)db, id);
    if (!s) {
        return fail_result("Staff not found");
    }
    for (int i = 0; i < db->workorder_count; i++) {
        const WorkOrder *w = &db->workorders[i];
        if (w->status == WO_CLOSED) {
            continue;
        }
        if (w->tech_id == id || w->cs_id == id) {
            return fail_result("Staff assigned to open work orders");
        }
    }
    return ok_result();
}

ShopValidation shop_can_delete_workorder(const ShopDB *db, int id)
{
    WorkOrder *w = shop_find_workorder((ShopDB *)db, id);
    if (!w) {
        return fail_result("Work order not found");
    }
    if (w->status == WO_IN_PROGRESS) {
        return fail_result("Close or reassign in-progress WO first");
    }
    return ok_result();
}
