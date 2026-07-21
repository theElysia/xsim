module mux_direct;
    reg [1:0] sel;
    reg [7:0] a, b, c, d;
    reg [7:0] y_if, y_case;

    always_comb begin
        if (sel == 2'b00)      y_if = a;
        else if (sel == 2'b01) y_if = b;
        else if (sel == 2'b10) y_if = c;
        else                   y_if = d;
    end

    always_comb begin
        case (sel)
            2'b00: y_case = a;
            2'b01: y_case = b;
            2'b10: y_case = c;
            default: y_case = d;
        endcase
    end

    initial begin
        a = 8'h0A; b = 8'h0B; c = 8'h0C; d = 8'h0D;
        sel = 2'b00; #1;
        sel = 2'b01; #1;
        sel = 2'b10; #1;
        sel = 2'b11; #1;
        $finish;
    end
endmodule
