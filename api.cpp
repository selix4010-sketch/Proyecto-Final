#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #ifndef UNIX_PATH_MAX
    #define UNIX_PATH_MAX 108
    struct sockaddr_un {
        ADDRESS_FAMILY sun_family;
        char sun_path[UNIX_PATH_MAX];
    };
    #endif
#endif

#include <iostream>
#include <vector>
#include <fstream>
#include <algorithm>
#include <mutex>

#include "httplib.h"    
#include "json.hpp"     
#include "cafe_inventario.h"

using namespace std;
using namespace httplib;

vector<CafeInventario> inventario_db;
int proximo_id = 1;
mutex db_mutex; 
const string archivo_datos = "inventario.dat";

void guardar_inventario_con_lock_adquirido() {
    json j_array = json::array(); 
    for (const auto& c : inventario_db) j_array.push_back(c); 
    ofstream archivo(archivo_datos);
    if (archivo.is_open()) archivo << j_array.dump(4);
}

void cargar_inventario() {
    lock_guard<mutex> lock(db_mutex); 
    ifstream archivo(archivo_datos);
    if (archivo.is_open()) {
        try {
            json j_array_leido; 
            archivo >> j_array_leido;
            if (j_array_leido.is_array()) { 
                for (const auto& j_cafe : j_array_leido) {
                    CafeInventario c = j_cafe.get<CafeInventario>(); 
                    inventario_db.push_back(c);
                    if (c.id >= proximo_id) proximo_id = c.id + 1;
                }
            }
        } catch (...) {}
    }
}

int main(void) {
    Server svr;
    cargar_inventario(); 

    // --- CONFIGURACIÓN CORS SEGURA ---
    auto set_cors = [](Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "Content-Type");
    };

    auto cors_handler = [&](const Request&, Response& res) {
        set_cors(res);
        res.status = 200;
    };

    // Asignamos OPTIONS explícitamente a las 4 rutas
    svr.Options("/cafes", cors_handler);
    svr.Options("/cafe/crear", cors_handler);
    svr.Options("/cafe/editar", cors_handler);
    svr.Options("/cafe/eliminar", cors_handler);

    // --- 1. OBTENER TODO EL INVENTARIO ---
    svr.Get("/cafes", [&](const Request&, Response& res) {
        set_cors(res);
        lock_guard<mutex> lock(db_mutex);
        json j_array_respuesta = inventario_db;
        res.set_content(j_array_respuesta.dump(4), "application/json");
    });

    // --- 2. CREAR NUEVO ---
    svr.Post("/cafe/crear", [&](const Request& req, Response& res) {
        set_cors(res);
        try {
            if (req.body.empty()) throw runtime_error("Body vacio");
            json j_body = json::parse(req.body); 
            CafeInventario c_nuevo;
            from_json(j_body, c_nuevo); 

            lock_guard<mutex> lock(db_mutex); 
            c_nuevo.id = proximo_id++; 
            inventario_db.push_back(c_nuevo);
            guardar_inventario_con_lock_adquirido(); 

            res.status = 201; 
            res.set_content("{\"status\":\"ok\"}", "application/json");
        } catch (...) { res.status = 400; }
    });

    // --- 3. EDITAR EXISTENTE ---
    svr.Post("/cafe/editar", [&](const Request& req, Response& res) {
        set_cors(res);
        try {
            if (req.body.empty()) throw runtime_error("Body vacio");
            json j_actualizacion = json::parse(req.body);
            int id_buscado = j_actualizacion.at("id").get<int>(); // Extraemos ID del JSON
            
            lock_guard<mutex> lock(db_mutex);
            auto it = find_if(inventario_db.begin(), inventario_db.end(), 
                              [id_buscado](const CafeInventario& c){ return c.id == id_buscado; });

            if (it != inventario_db.end()) {
                if (j_actualizacion.contains("nombre")) it->nombre = j_actualizacion["nombre"].get<string>();
                if (j_actualizacion.contains("variedad")) it->variedad = j_actualizacion["variedad"].get<string>();
                if (j_actualizacion.contains("tueste")) it->tueste = j_actualizacion["tueste"].get<string>();
                if (j_actualizacion.contains("precio")) it->precio = j_actualizacion["precio"].get<double>();
                if (j_actualizacion.contains("gramos")) it->gramos = j_actualizacion["gramos"].get<int>();
                
                guardar_inventario_con_lock_adquirido();
                res.set_content("{\"status\":\"ok\"}", "application/json");
            } else { res.status = 404; }
        } catch (...) { res.status = 400; }
    });

    // --- 4. ELIMINAR ---
    svr.Post("/cafe/eliminar", [&](const Request& req, Response& res) {
        set_cors(res);
        try {
            if (req.body.empty()) throw runtime_error("Body vacio");
            json j_body = json::parse(req.body);
            int id_buscado = j_body.at("id").get<int>();

            lock_guard<mutex> lock(db_mutex);
            auto it = find_if(inventario_db.begin(), inventario_db.end(),
                              [id_buscado](const CafeInventario& c) { return c.id == id_buscado; });

            if (it != inventario_db.end()) {
                inventario_db.erase(it); 
                guardar_inventario_con_lock_adquirido();
                res.status = 200; 
                res.set_content("{\"status\":\"ok\"}", "application/json");
            } else { res.status = 404; }
        } catch (...) { res.status = 400; }
    });
    
    cout << "Sistema de Inventario en linea: http://127.0.0.1:8080" << endl;
    svr.listen("127.0.0.1", 8080); 
    return 0;
}